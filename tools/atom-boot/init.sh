#!/bin/busybox sh
# SPDX-License-Identifier: GPL-2.0
# Atom initramfs init: discover the rootfs by content, grow it to the
# partition size, and fall back to an on-screen rescue message + serial shell.
/bin/busybox --install -s /bin
export PATH=/bin:/sbin:/usr/bin:/usr/sbin

log() {
	echo "atom-init: $*" > /dev/kmsg 2>/dev/null
	echo "atom-init: $*" >&2
}

mount -t devtmpfs devtmpfs /dev
mkdir -p /dev/pts /dev/shm
mount -t devpts devpts /dev/pts
mount -t proc proc /proc
mount -t sysfs sysfs /sys

# Clear the pending recovery BCB (first 2048 bytes only) as early as possible,
# so a crash or any later reboot returns to the normal Android/recovery boot.
i=0
while [ ! -b /dev/sdc2 ] && [ $i -lt 3 ]; do
	sleep 1
	i=$((i+1))
done
if [ -b /dev/sdc2 ]; then
	ue=$(cat /sys/class/block/sdc2/uevent 2>/dev/null)
	sz=$(cat /sys/class/block/sdc2/size 2>/dev/null)
	pt=$(cat /sys/class/block/sdc2/partition 2>/dev/null)
	ok=0
	case "$ue" in *PARTNAME=misc*) ok=1 ;; esac
	if [ "$ok" = 0 ] && [ "$sz" = 8192 ] && [ "$pt" = 2 ]; then
		case "$ue" in *DEVNAME=sdc2*) ok=1 ;; esac
	fi
	if [ "$ok" = 1 ] && [ "$sz" = 8192 ]; then
		dd if=/dev/sdc2 of=/run/atom-misc-bcb.bak bs=2048 count=1 2>/dev/null
		dd if=/dev/zero of=/dev/sdc2 bs=2048 count=1 2>/dev/null
		sync
		log "cleared misc BCB (2048B)"
	else
		log "WARN /dev/sdc2 not confirmed misc(sz=$sz pt=$pt), skip clear"
	fi
else
	log "WARN /dev/sdc2 missing, misc not cleared"
fi

rescue() {
	log "entering rescue: $*"
	if [ -c /dev/watchdog ] && [ -x /bin/watchdog ]; then
		watchdog /dev/watchdog >/dev/null 2>&1 &
		log "watchdog keepalive started"
	fi
	# Bring up a rescue-only CDC ACM gadget so the shell is reachable over USB
	# serial (COM14). The normal rootfs boot does not use this gadget.
	mkdir -p /sys/kernel/config
	mount -t configfs none /sys/kernel/config 2>/dev/null
	G=/sys/kernel/config/usb_gadget/atom_rescue
	if [ -d /sys/kernel/config/usb_gadget ] && [ ! -d "$G" ]; then
		mkdir -p "$G/strings/0x409" "$G/configs/c.1/strings/0x409" "$G/functions/acm.rescue"
		echo 0x1d6b > "$G/idVendor"
		echo 0x0104 > "$G/idProduct"
		echo "AtomRescue" > "$G/strings/0x409/serialnumber"
		echo "Xiaomi" > "$G/strings/0x409/manufacturer"
		echo "Redmi10X Rescue ACM" > "$G/strings/0x409/product"
		echo "CDC ACM" > "$G/configs/c.1/strings/0x409/configuration"
		ln -sf "$G/functions/acm.rescue" "$G/configs/c.1/acm.rescue" 2>/dev/null
		UDC=""
		i=0
		while [ $i -lt 15 ]; do
			for u in /sys/class/udc/*; do
				[ -e "$u" ] || continue
				case "$u" in */dummy_udc.*) continue ;; esac
				UDC=${u##*/}
				break
			done
			[ -n "$UDC" ] && break
			sleep 1
			i=$((i+1))
		done
		if [ -n "$UDC" ]; then
			echo "$UDC" > "$G/UDC"
			log "rescue acm: bound UDC=$UDC"
		else
			log "rescue acm: no UDC found"
		fi
	fi
	i=0
	while [ $i -lt 10 ] && [ ! -c /dev/ttyGS0 ]; do
		sleep 1
		i=$((i+1))
	done
	if [ -c /dev/ttyGS0 ]; then
		log "rescue acm: /dev/ttyGS0 ready"
	else
		log "rescue acm: /dev/ttyGS0 missing"
	fi
	if [ -x /bin/atom-rescue-fb ]; then
		/bin/atom-rescue-fb \
			"ATOM RESCUE MODE" \
			"rootfs not found" \
			"check linuxdata / rootfs partition" \
			"USB serial shell: COM14 (ttyGS0)" \
			"UART shell: ttyS0 921600" \
			"reboot to try again" >/dev/kmsg 2>&1
		log "rescue screen rc=$?"
	else
		log "WARN atom-rescue-fb missing"
	fi
	for t in /dev/ttyS0 /dev/ttyGS0; do
		if [ -c "$t" ]; then
			(
				while true; do
					setsid sh -i <"$t" >"$t" 2>&1
					sleep 1
				done
			) &
			log "rescue shell respawn on $t"
		fi
	done
	while true; do
		sleep 3600
	done
}

CMDLINE=" $(cat /proc/cmdline) "
FORCE_RESCUE=0
for w in $CMDLINE; do
	case "$w" in
	atom.rescue=1|atom.rescue=force) FORCE_RESCUE=1 ;;
	esac
done
if [ "$FORCE_RESCUE" = 1 ]; then
	rescue "forced by atom.rescue=1"
fi

FOUND_NAME=""
FOUND_DEV=""

scan_rootfs() {
	for phase in 1 2; do
		for b in /sys/class/block/*; do
			[ -e "$b/partition" ] || continue
			name=${b##*/}
			[ -b "/dev/$name" ] || continue
			info=$(blkid "/dev/$name" 2>/dev/null)
			case "$info" in
			*TYPE=\"ext4\"*) ;;
			*) continue ;;
			esac
			pref=0
			ue=$(cat "$b/uevent" 2>/dev/null)
			case "$ue" in *PARTNAME=linuxdata*) pref=1 ;; esac
			case "$info" in
			*LABEL=\"linuxdata\"*|*LABEL=\"atom-rootfs\"*) pref=1 ;;
			esac
			if [ "$phase" = 1 ] && [ "$pref" = 0 ]; then
				continue
			fi
			if [ "$phase" = 2 ] && [ "$pref" = 1 ]; then
				continue
			fi
			mkdir -p /tmp/probe
			if mount -t ext4 -o ro,noload "/dev/$name" /tmp/probe 2>/dev/null; then
				isfs=0
				[ -e /tmp/probe/README-ATOM-ROOTFS.txt ] && isfs=1
				[ -e /tmp/probe/etc/atom-rootfs-release ] && isfs=1
				if [ -e /tmp/probe/etc/os-release ] && \
				   [ -e /tmp/probe/sbin/init ]; then
					isfs=1
				fi
				if [ "$isfs" = 1 ]; then
					umount /tmp/probe
					FOUND_NAME=$name
					FOUND_DEV=/dev/$name
					return 0
				fi
				umount /tmp/probe
			fi
		done
	done
	return 1
}

tries=0
while [ $tries -lt 30 ]; do
	if scan_rootfs; then
		break
	fi
	tries=$((tries+1))
	sleep 2
done
if [ -z "$FOUND_NAME" ]; then
	rescue "rootfs not found after $((tries*2))s"
fi

sec=$(cat "/sys/class/block/$FOUND_NAME/size" 2>/dev/null)
pbytes=$(awk -v s="$sec" 'BEGIN { if (s > 0) printf "%.0f", s * 512; else print 0 }')
log "rootfs auto: dev=$FOUND_DEV part_bytes=$pbytes"

mkdir -p /newroot
MNT_RW=1
if mount -t ext4 -o rw "$FOUND_DEV" /newroot 2>/dev/null; then
	log "mounted rw $FOUND_DEV"
else
	MNT_RW=0
	log "WARN rw mount failed, trying ro"
	if mount -t ext4 -o ro "$FOUND_DEV" /newroot 2>/dev/null; then
		log "mounted ro $FOUND_DEV"
	else
		rescue "mount failed for $FOUND_DEV"
	fi
fi

# Grow the filesystem to fill a larger partition, using the rootfs's own
# resize2fs. Failure is non-fatal: an unchanged filesystem still boots.
MOVED=0
if [ "$MNT_RW" = 1 ]; then
	fs_kb=$(df -P -k /newroot 2>/dev/null | awk 'NR==2 {print $2}')
	if [ -n "$fs_kb" ]; then
		need=$(awk -v p="$pbytes" -v f="$fs_kb" \
			'BEGIN { print (p > f * 1024 + 8388608) ? 1 : 0 }')
		if [ "$need" = 1 ]; then
			RESIZE_REL=""
			for rel in /usr/bin/resize2fs /usr/sbin/resize2fs /sbin/resize2fs /bin/resize2fs; do
				if [ -x "/newroot$rel" ]; then
					RESIZE_REL=$rel
					break
				fi
			done
			if [ -n "$RESIZE_REL" ]; then
				mkdir -p /newroot/dev /newroot/proc /newroot/sys
				mount --move /dev /newroot/dev 2>/dev/null
				mount --move /proc /newroot/proc 2>/dev/null
				mount --move /sys /newroot/sys 2>/dev/null
				MOVED=1
				echo "atom-init: rootfs grow: part=$pbytes fs=$((fs_kb*1024)) via $RESIZE_REL" > /newroot/dev/kmsg
				chroot /newroot "$RESIZE_REL" "$FOUND_DEV" > /newroot/dev/kmsg 2>&1
				rrc=$?
				echo "atom-init: resize2fs rc=$rrc" > /newroot/dev/kmsg
			else
				log "WARN resize2fs not found in rootfs, skip grow"
			fi
		else
			log "rootfs grow: fs=$((fs_kb*1024)) part=$pbytes, no-op"
		fi
	fi
fi

if [ "$MOVED" = 0 ]; then
	mount --move /dev /newroot/dev
	mount --move /proc /newroot/proc
	mount --move /sys /newroot/sys
fi
exec switch_root /newroot /sbin/init
