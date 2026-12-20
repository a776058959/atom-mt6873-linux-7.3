// SPDX-License-Identifier: GPL-2.0
/*
 * atom-audio-tone: static raw-ALSA probe for MT6875 Stage13A/13B bring-up.
 * Enumerates controlC0, enables the machine "Headphone Jack" DAPM pin switch,
 * then writes ~2 s of 1 kHz stereo S16_LE at 48 kHz to the first usable
 * playback PCM. Every step logs an ATOM_AUDIO_TEST line to the journal.
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <sound/asound.h>

#define LOG(fmt, ...) do { printf("ATOM_AUDIO_TEST " fmt "\n", ##__VA_ARGS__); fflush(stdout); } while (0)

static void params_any(struct snd_pcm_hw_params *hw)
{
	unsigned int i;

	/* alsa-lib snd_pcm_hw_params_any(): empty masks/intervals are rejected by refine. */
	memset(hw, 0, sizeof(*hw));
	for (i = 0; i < sizeof(hw->masks) / sizeof(hw->masks[0]); i++)
		memset(&hw->masks[i], 0xff, sizeof(hw->masks[i]));
	for (i = 0; i < sizeof(hw->intervals) / sizeof(hw->intervals[0]); i++)
		hw->intervals[i].max = UINT_MAX;
}

static int set_mask_single(struct snd_mask *m, unsigned int bit)
{
	memset(m, 0, sizeof(*m));
	if (bit >= 256)
		return -1;
	m->bits[bit >> 5] |= 1U << (bit & 31);
	return 0;
}

static int set_interval_exact(struct snd_interval *i, unsigned int v)
{
	memset(i, 0, sizeof(*i));
	i->min = v;
	i->max = v;
	i->integer = 1;
	return 0;
}

static int set_interval_range(struct snd_interval *i, unsigned int lo, unsigned int hi)
{
	memset(i, 0, sizeof(*i));
	i->min = lo;
	i->max = hi;
	i->integer = 1;
	return 0;
}

static struct snd_ctl_elem_id *ctrl_ids;
static unsigned int ctrl_count;

static int enumerate_controls(int ctlfd)
{
	struct snd_ctl_elem_list list;
	struct snd_ctl_elem_id *ids;
	unsigned int count;

	memset(&list, 0, sizeof(list));
	if (ioctl(ctlfd, SNDRV_CTL_IOCTL_ELEM_LIST, &list) < 0) {
		LOG("ctl_list_count_failed errno=%d", errno);
		return -1;
	}
	count = list.count;
	ids = calloc(count ? count : 1, sizeof(*ids));
	if (!ids)
		return -1;
	memset(&list, 0, sizeof(list));
	list.offset = 0;
	list.space = count;
	/* uapi ABI: pids points to a userspace array filled by the kernel. */
	list.pids = ids;
	if (ioctl(ctlfd, SNDRV_CTL_IOCTL_ELEM_LIST, &list) < 0) {
		LOG("ctl_list_failed count=%u errno=%d", count, errno);
		free(ids);
		return -1;
	}
	ctrl_count = list.used;
	ctrl_ids = calloc(ctrl_count ? ctrl_count : 1, sizeof(*ctrl_ids));
	if (!ctrl_ids) {
		free(ids);
		return -1;
	}
	memcpy(ctrl_ids, ids, ctrl_count * sizeof(*ctrl_ids));
	free(ids);
	LOG("ctl_count=%u", ctrl_count);
	return 0;
}

static void dump_controls(int ctlfd)
{
	unsigned int i;

	for (i = 0; i < ctrl_count; i++) {
		struct snd_ctl_elem_info info;
		struct snd_ctl_elem_value val;
		const char *typ = "?";
		long v = 0, vmax = 0;

		memset(&info, 0, sizeof(info));
		info.id = ctrl_ids[i];
		if (ioctl(ctlfd, SNDRV_CTL_IOCTL_ELEM_INFO, &info) < 0) {
			LOG("ctl_info_failed name=%s errno=%d", (const char *)ctrl_ids[i].name, errno);
			continue;
		}
		memset(&val, 0, sizeof(val));
		val.id = ctrl_ids[i];
		if (ioctl(ctlfd, SNDRV_CTL_IOCTL_ELEM_READ, &val) < 0) {
			LOG("ctl_read_failed name=%s errno=%d", (const char *)ctrl_ids[i].name, errno);
			continue;
		}
		switch (info.type) {
		case SNDRV_CTL_ELEM_TYPE_BOOLEAN:
			typ = "bool"; v = val.value.integer.value[0]; vmax = info.value.integer.max;
			break;
		case SNDRV_CTL_ELEM_TYPE_INTEGER:
			typ = "int"; v = val.value.integer.value[0]; vmax = info.value.integer.max;
			break;
		case SNDRV_CTL_ELEM_TYPE_INTEGER64:
			typ = "int64"; v = (long)val.value.integer64.value[0]; vmax = info.value.integer64.max;
			break;
		case SNDRV_CTL_ELEM_TYPE_ENUMERATED:
			typ = "enum"; v = val.value.enumerated.item[0]; vmax = info.value.enumerated.items;
			break;
		case SNDRV_CTL_ELEM_TYPE_BYTES:
			typ = "bytes"; break;
		default:
			typ = "other"; break;
		}
		LOG("ctl numid=%u iface=%u name=\"%s\" index=%u type=%s val=%ld max=%ld count=%u",
		    info.id.numid, info.id.iface, (const char *)info.id.name, info.id.index, typ, v, vmax,
		    info.count);
	}
}

static int set_control(int ctlfd, const char *name, int value)
{
	unsigned int i;

	for (i = 0; i < ctrl_count; i++) {
		struct snd_ctl_elem_info info;
		struct snd_ctl_elem_value val;
		unsigned int k, n;

		if (strcmp((const char *)ctrl_ids[i].name, name) != 0)
			continue;
		memset(&info, 0, sizeof(info));
		info.id = ctrl_ids[i];
		if (ioctl(ctlfd, SNDRV_CTL_IOCTL_ELEM_INFO, &info) < 0) {
			LOG("ctl_info_failed name=\"%s\" errno=%d", name, errno);
			return -1;
		}
		memset(&val, 0, sizeof(val));
		val.id = ctrl_ids[i];
		if (info.type == SNDRV_CTL_ELEM_TYPE_INTEGER) {
			n = info.count;
			if (n > 128)
				n = 128;
			for (k = 0; k < n; k++)
				val.value.integer.value[k] = value;
		} else if (info.type == SNDRV_CTL_ELEM_TYPE_ENUMERATED) {
			if (value < 0 || info.value.enumerated.items == 0 ||
			    (unsigned int)value >= info.value.enumerated.items) {
				LOG("ctl_enum_out_of_range name=\"%s\" value=%d items=%u",
				    name, value, info.value.enumerated.items);
				return -1;
			}
			n = info.count;
			if (n > 128)
				n = 128;
			for (k = 0; k < n; k++)
				val.value.enumerated.item[k] = value;
		} else if (info.type == SNDRV_CTL_ELEM_TYPE_BOOLEAN) {
			n = info.count;
			if (n > 128)
				n = 128;
			for (k = 0; k < n; k++)
				val.value.integer.value[k] = value ? 1 : 0;
		} else {
			LOG("ctl_type_unsupported name=\"%s\" type=%u", name, info.type);
			return -1;
		}
		if (ioctl(ctlfd, SNDRV_CTL_IOCTL_ELEM_WRITE, &val) < 0) {
			LOG("ctl_write_failed name=\"%s\" value=%d type=%u errno=%d",
			    name, value, info.type, errno);
			return -1;
		}
		LOG("ctl_set name=\"%s\" value=%d type=%u numid=%u", name, value, info.type, info.id.numid);
		return 0;
	}
	LOG("ctl_missing name=\"%s\"", name);
	return -1;
}

static int set_volume_percent(int ctlfd, const char *name, int percent)
{
	unsigned int i;

	for (i = 0; i < ctrl_count; i++) {
		struct snd_ctl_elem_info info;
		struct snd_ctl_elem_value val;
		long max, target;
		unsigned int k, n;

		if (strcmp((const char *)ctrl_ids[i].name, name) != 0)
			continue;
		memset(&info, 0, sizeof(info));
		info.id = ctrl_ids[i];
		if (ioctl(ctlfd, SNDRV_CTL_IOCTL_ELEM_INFO, &info) < 0) {
			LOG("ctl_info_failed name=\"%s\" errno=%d", name, errno);
			return -1;
		}
		if (info.type != SNDRV_CTL_ELEM_TYPE_INTEGER) {
			LOG("ctl_volume_type_unsupported name=\"%s\" type=%u", name, info.type);
			return -1;
		}
		max = info.value.integer.max;
		target = max * percent / 100;
		if (target < 1)
			target = 1;
		if (target > max)
			target = max;
		n = info.count;
		if (n > 128)
			n = 128;
		memset(&val, 0, sizeof(val));
		val.id = ctrl_ids[i];
		for (k = 0; k < n; k++)
			val.value.integer.value[k] = target;
		if (ioctl(ctlfd, SNDRV_CTL_IOCTL_ELEM_WRITE, &val) < 0) {
			LOG("ctl_write_failed name=\"%s\" errno=%d", name, errno);
			return -1;
		}
		LOG("ctl_set name=\"%s\" value=%ld max=%ld count=%u percent=%d numid=%u",
		    name, target, max, info.count, percent, info.id.numid);
		return 0;
	}
	LOG("ctl_missing name=\"%s\"", name);
	return -1;
}

static int setup_hw_params(int pcmfd, unsigned int *period_size, unsigned int *buffer_size)
{
	struct snd_pcm_hw_params hw;
	int ret;

	params_any(&hw);
	set_mask_single(&hw.masks[SNDRV_PCM_HW_PARAM_ACCESS - SNDRV_PCM_HW_PARAM_FIRST_MASK],
			SNDRV_PCM_ACCESS_RW_INTERLEAVED);
	set_mask_single(&hw.masks[SNDRV_PCM_HW_PARAM_FORMAT - SNDRV_PCM_HW_PARAM_FIRST_MASK],
			SNDRV_PCM_FORMAT_S16_LE);
	set_mask_single(&hw.masks[SNDRV_PCM_HW_PARAM_SUBFORMAT - SNDRV_PCM_HW_PARAM_FIRST_MASK],
			SNDRV_PCM_SUBFORMAT_STD);
	set_interval_exact(&hw.intervals[SNDRV_PCM_HW_PARAM_SAMPLE_BITS - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL], 16);
	set_interval_exact(&hw.intervals[SNDRV_PCM_HW_PARAM_CHANNELS - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL], 2);
	set_interval_exact(&hw.intervals[SNDRV_PCM_HW_PARAM_RATE - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL], 48000);
	set_interval_range(&hw.intervals[SNDRV_PCM_HW_PARAM_PERIOD_SIZE - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL], 256, 4096);
	set_interval_range(&hw.intervals[SNDRV_PCM_HW_PARAM_BUFFER_SIZE - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL], 1024, 32768);
	ret = ioctl(pcmfd, SNDRV_PCM_IOCTL_HW_PARAMS, &hw);
	if (ret < 0) {
		LOG("pcm_hw_params_failed errno=%d", errno);
		return -1;
	}
	*period_size = hw.intervals[SNDRV_PCM_HW_PARAM_PERIOD_SIZE - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL].min;
	*buffer_size = hw.intervals[SNDRV_PCM_HW_PARAM_BUFFER_SIZE - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL].min;
	if (!*period_size || *period_size > 65536)
		*period_size = 1024;
	if (!*buffer_size || *buffer_size > 262144)
		*buffer_size = *period_size * 4;
	LOG("pcm_hw_params_ok format=S16_LE rate=48000 channels=2 period=%u buffer=%u",
	    *period_size, *buffer_size);
	return 0;
}

static int setup_sw_params(int pcmfd, unsigned int period_size, unsigned int buffer_size)
{
	struct snd_pcm_sw_params sw;

	memset(&sw, 0, sizeof(sw));
	sw.tstamp_mode = SNDRV_PCM_TSTAMP_NONE;
	sw.period_step = 1;
	sw.sleep_min = 0;
	sw.avail_min = period_size;
	sw.xfer_align = 1;
	sw.start_threshold = period_size;
	sw.stop_threshold = buffer_size;
	sw.silence_threshold = buffer_size;
	sw.silence_size = 0;
	sw.boundary = 0x7fffffffUL;
	return ioctl(pcmfd, SNDRV_PCM_IOCTL_SW_PARAMS, &sw);
}

static int write_chunk(int pcmfd, int16_t *buf, unsigned int frames)
{
	struct snd_xferi xfer;
	unsigned int done = 0;
	int ret;

	while (done < frames) {
		memset(&xfer, 0, sizeof(xfer));
		xfer.buf = buf + done * 2;
		xfer.frames = frames - done;
		ret = ioctl(pcmfd, SNDRV_PCM_IOCTL_WRITEI_FRAMES, &xfer);
		if (ret < 0) {
			LOG("pcm_write_failed errno=%d", errno);
			return -1;
		}
		if (!xfer.result) {
			LOG("pcm_write_zero");
			return -1;
		}
		done += xfer.result;
	}
	return 0;
}

static int play_tone(int pcmfd, unsigned int period_size)
{
	const unsigned int rate = 48000, cycles = 4;
	const unsigned int cycle_frames = 3 * rate;      /* 2 s ring + 1 s silence */
	const unsigned int on_frames = 2 * rate;
	const unsigned int segment_frames = rate / 4;    /* 0.25 s per frequency */
	const unsigned long long total_frames = (unsigned long long)cycles * cycle_frames;
	unsigned int frames_per_chunk = period_size;
	int16_t *buf;
	unsigned long long written = 0, next_mark = 0;
	unsigned int chunk, j, cycle = 1, last_seg = 0xffffffffU;
	double phase = 0.0, step = 0.0, two_pi = 2.0 * 3.14159265358979323846;
	int ret;

	if (!frames_per_chunk || frames_per_chunk > 8192)
		frames_per_chunk = 4096;
	buf = malloc(frames_per_chunk * 2 * sizeof(int16_t));
	if (!buf)
		return -1;
	ret = ioctl(pcmfd, SNDRV_PCM_IOCTL_PREPARE);
	if (ret < 0) {
		LOG("pcm_prepare_failed errno=%d", errno);
		free(buf);
		return -1;
	}
	LOG("pcm_ring_start cycles=%u total_frames=%llu cycle_frames=%u on_frames=%u chunk_frames=%u amp=9000",
	    cycles, total_frames, cycle_frames, on_frames, frames_per_chunk);
	while (written < total_frames) {
		if (written >= next_mark) {
			LOG("ring_cycle_start cycle=%u", cycle);
			next_mark += cycle_frames;
		}
		chunk = frames_per_chunk;
		if (written + chunk > total_frames)
			chunk = (unsigned int)(total_frames - written);
		for (j = 0; j < chunk; j++) {
			unsigned int pos = (unsigned int)((written + j) % cycle_frames);
			int16_t v = 0;

			if (pos == 0) {
				phase = 0.0;
				last_seg = 0xffffffffU;
			}
			if (pos < on_frames) {
				unsigned int seg = pos / segment_frames;
				if (seg != last_seg) {
					double freq = (seg & 1U) ? 1100.0 : 880.0;
					step = two_pi * freq / (double)rate;
					last_seg = seg;
				}
				v = (int16_t)(9000.0 * sin(phase));
				phase += step;
				if (phase >= two_pi)
					phase -= two_pi;
			}
			buf[2 * j] = v;
			buf[2 * j + 1] = v;
		}
		if (write_chunk(pcmfd, buf, chunk) < 0) {
			free(buf);
			return -1;
		}
		written += chunk;
		if (written >= next_mark) {
			LOG("ring_cycle_done cycle=%u written_frames=%llu", cycle, written);
			cycle++;
		}
	}
	ret = ioctl(pcmfd, SNDRV_PCM_IOCTL_DRAIN);
	LOG("pcm_drain ret=%d errno=%d", ret, ret < 0 ? errno : 0);
	ioctl(pcmfd, SNDRV_PCM_IOCTL_DROP);
	free(buf);
	return ret < 0 ? -1 : 0;
}


static int play_speaker_test(int pcmfd, unsigned int period_size, unsigned int rounds)
{
	const unsigned int rate = 48000, tone_frames = 96000; /* 2.0 s */
	const unsigned int gap_frames = 19200; /* 0.4 s */
	const unsigned int total_frames = rounds * tone_frames + (rounds - 1) * gap_frames;
	unsigned int frames_per_chunk = period_size, written = 0, j;
	int16_t *buf;
	double phase = 0.0, step = 2.0 * 3.14159265358979323846 * 1000.0 / rate;
	int ret;

	if (!frames_per_chunk || frames_per_chunk > 8192)
		frames_per_chunk = 4096;
	buf = malloc(frames_per_chunk * 2 * sizeof(int16_t));
	if (!buf)
		return -1;
	ret = ioctl(pcmfd, SNDRV_PCM_IOCTL_PREPARE);
	if (ret < 0) {
		LOG("speaker_prepare_failed errno=%d", errno);
		free(buf);
		return -1;
	}
	LOG("speaker_tone_start rate=%u total_frames=%u freq=1000 amp=4000 rounds=%u",
	    rate, total_frames, rounds);
	while (written < total_frames) {
		unsigned int chunk = frames_per_chunk;
		if (written + chunk > total_frames)
			chunk = total_frames - written;
		for (j = 0; j < chunk; j++) {
			unsigned int pos = (written + j) % (tone_frames + gap_frames);
			int16_t v = 0;

			if (pos < tone_frames) {
				v = (int16_t)(4000.0 * sin(phase));
				phase += step;
				if (phase >= 2.0 * 3.14159265358979323846)
					phase -= 2.0 * 3.14159265358979323846;
			} else if (pos == tone_frames) {
				phase = 0.0;
			}
			buf[2 * j] = v;
			buf[2 * j + 1] = v;
		}
		if (write_chunk(pcmfd, buf, chunk) < 0) {
			free(buf);
			return -1;
		}
		written += chunk;
	}
	ret = ioctl(pcmfd, SNDRV_PCM_IOCTL_DRAIN);
	LOG("speaker_tone_drain ret=%d errno=%d", ret, ret < 0 ? errno : 0);
	ioctl(pcmfd, SNDRV_PCM_IOCTL_DROP);
	free(buf);
	return ret < 0 ? -1 : 0;
}

int main(int argc, char **argv)
{
	int ctlfd = -1, pcmfd = -1;
	unsigned int card = 0, dev, pdev, pcmdev = 0, period_size = 0, buffer_size = 0;
	char path[64];
	struct snd_pcm_info info;

	bool speaker_dsp = argc > 1 && (!strcmp(argv[1], "--speaker-dsp") ||
					!strcmp(argv[1], "speaker-dsp"));
	bool speaker = speaker_dsp || (argc > 1 && (!strcmp(argv[1], "--speaker") ||
						    !strcmp(argv[1], "speaker")));

	LOG("begin uid=%d mode=%s", getuid(),
	    speaker_dsp ? "speaker-dsp" : (speaker ? "speaker" : "earpiece"));
	for (card = 0; card < 4; card++) {
		snprintf(path, sizeof(path), "/dev/snd/controlC%u", card);
		ctlfd = open(path, O_RDWR);
		if (ctlfd >= 0)
			break;
	}
	if (ctlfd < 0) {
		LOG("no_control_device errno=%d", errno);
		return 2;
	}
	LOG("control_card=%u", card);
	if (enumerate_controls(ctlfd) < 0)
		return 2;
	dump_controls(ctlfd);
	if (!speaker) {
		if (set_control(ctlfd, "Headphone Jack Switch", 1) < 0)
			set_control(ctlfd, "Headphone Jack", 1);
		set_control(ctlfd, "Earpiece Switch", 1);
		/* AFE DL1 -> ADDA playback matrix switches (see mt6875-dai-adda.c routes). */
		set_control(ctlfd, "ADDA_DL_CH1 DL1_CH1", 1);
		set_control(ctlfd, "ADDA_DL_CH2 DL1_CH2", 1);
		/* Codec DAC input and output muxes (see mt6359.c mux maps). */
		set_control(ctlfd, "DAC In Mux", 0);   /* Normal Path */
		set_control(ctlfd, "HP Mux", 2);       /* Audio Playback */
		set_control(ctlfd, "RCV Mux", 2);      /* Voice Playback */
		set_volume_percent(ctlfd, "Headset Volume", 75);
		set_volume_percent(ctlfd, "Handset Volume", 75);
	} else {
		/* AFE DL2 -> I2S3 playback matrix switches (see mt6875-dai-i2s.c routes). */
		set_control(ctlfd, "I2S3_CH1 DL2_CH1", 1);
		set_control(ctlfd, "I2S3_CH2 DL2_CH2", 1);
		if (speaker_dsp) {
			/* Route PCM through CS35L41 DSP1 so WM_ADSP loads spk-prot firmware. */
			if (set_control(ctlfd, "DSP1 Preload Switch", 1) < 0 ||
			    set_control(ctlfd, "PCM Source", 1) < 0) {
				LOG("speaker_dsp_route_failed");
				close(ctlfd);
				return 4;
			}
		}
	}
	for (dev = 0; dev < 16; dev++) {
		int open_err;

		pdev = speaker ? 15 - dev : dev;
		snprintf(path, sizeof(path), "/dev/snd/pcmC%uD%up", card, pdev);
		pcmfd = open(path, O_RDWR);
		if (pcmfd < 0) {
			open_err = errno;
			if (pdev < 4)
				LOG("pcm_open_failed device=%u errno=%d", pdev, open_err);
			continue;
		}
		memset(&info, 0, sizeof(info));
		if (ioctl(pcmfd, SNDRV_PCM_IOCTL_INFO, &info) == 0) {
			LOG("pcm_open device=%u name=\"%s\" subname=\"%s\"", pdev, info.id, info.subname);
			if (speaker && !strstr((const char *)info.id, "Playback_2") &&
			    !strstr((const char *)info.subname, "Playback_2")) {
				close(pcmfd);
				pcmfd = -1;
				continue;
			}
		} else {
			LOG("pcm_info_failed device=%u errno=%d", pdev, errno);
			close(pcmfd);
			pcmfd = -1;
			continue;
		}
		if (setup_hw_params(pcmfd, &period_size, &buffer_size) == 0) {
			pcmdev = pdev;
			break;
		}
		LOG("pcm_try_next device=%u", pdev);
		close(pcmfd);
		pcmfd = -1;
	}
	if (pcmfd < 0) {
		LOG("no_usable_pcm");
		return 3;
	}
	LOG("pcm_device=%u", pcmdev);
	if (setup_sw_params(pcmfd, period_size, buffer_size) < 0)
		LOG("pcm_sw_params_failed errno=%d", errno);
	if (speaker)
		play_speaker_test(pcmfd, period_size, speaker_dsp ? 3 : 1);
	else
		play_tone(pcmfd, period_size);
	close(pcmfd);
	close(ctlfd);
	LOG("done");
	return 0;
}
