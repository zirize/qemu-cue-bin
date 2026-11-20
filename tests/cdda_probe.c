/*
 * Freestanding 32-bit Linux guest ATAPI CD-DA test probe (no libc needed).
 * Compile: gcc -m32 -nostdlib -fno-stack-protector -fno-pie -no-pie -O2 -o cdda_probe cdda_probe.c
 */

typedef unsigned char uint8_t;
typedef unsigned short uint16_t;
typedef unsigned int uint32_t;
typedef unsigned long long uint64_t;
typedef int int32_t;
typedef long long int64_t;

/* Linux i386 syscall numbers */
#define SYS_exit      1
#define SYS_write     4
#define SYS_open      5
#define SYS_close     6
#define SYS_ioctl     54
#define SYS_nanosleep 162
#define SYS_pread64   180

#define O_RDONLY   0
#define O_NONBLOCK 04000

/* Linux CDROM ioctl ABI */
#define CDROMPAUSE        0x5301
#define CDROMRESUME       0x5302
#define CDROMPLAYMSF      0x5303
#define CDROMREADTOCHDR   0x5305
#define CDROMREADTOCENTRY 0x5306
#define CDROMSTOP         0x5307
#define CDROMVOLCTRL      0x530a
#define CDROMSUBCHNL      0x530b
#define CDROMREADAUDIO    0x530e
#define CDROMVOLREAD      0x5313

#define CDROM_LBA          0x01
#define CDROM_MSF          0x02
#define CDROM_LEADOUT      0xaa
#define CDROM_DATA_TRACK   0x04
#define CD_FRAMESIZE_RAW   2352

#define CDROM_AUDIO_PLAYING   0x11
#define CDROM_AUDIO_PAUSED    0x12
#define CDROM_AUDIO_COMPLETED 0x13
#define CDROM_AUDIO_NO_STATUS 0x15

struct timespec32 {
    int32_t tv_sec;
    int32_t tv_nsec;
};

struct cdrom_tochdr {
    uint8_t cdth_trk0;
    uint8_t cdth_trk1;
};

struct cdrom_msf0 {
    uint8_t minute;
    uint8_t second;
    uint8_t frame;
};

union cdrom_addr {
    struct cdrom_msf0 msf;
    int32_t lba;
};

struct cdrom_tocentry {
    uint8_t cdte_track;
    uint8_t cdte_adr : 4;
    uint8_t cdte_ctrl : 4;
    uint8_t cdte_format;
    union cdrom_addr cdte_addr;
    uint8_t cdte_datamode;
};

struct cdrom_msf {
    uint8_t cdmsf_min0;
    uint8_t cdmsf_sec0;
    uint8_t cdmsf_frame0;
    uint8_t cdmsf_min1;
    uint8_t cdmsf_sec1;
    uint8_t cdmsf_frame1;
};

struct cdrom_subchnl {
    uint8_t cdsc_format;
    uint8_t cdsc_audiostatus;
    uint8_t cdsc_adr : 4;
    uint8_t cdsc_ctrl : 4;
    uint8_t cdsc_trk;
    uint8_t cdsc_ind;
    union cdrom_addr cdsc_absaddr;
    union cdrom_addr cdsc_reladdr;
};

struct cdrom_volctrl {
    uint8_t channel0;
    uint8_t channel1;
    uint8_t channel2;
    uint8_t channel3;
};

struct cdrom_read_audio {
    union cdrom_addr addr;
    uint8_t addr_format;
    int32_t nframes;
    uint8_t *buf;
};

static inline int32_t sc1(int32_t nr, int32_t a1)
{
    int32_t ret;
    __asm__ volatile("int $0x80" : "=a"(ret) : "a"(nr), "b"(a1) : "memory");
    return ret;
}

static inline int32_t sc2(int32_t nr, int32_t a1, int32_t a2)
{
    int32_t ret;
    __asm__ volatile("int $0x80" : "=a"(ret) : "a"(nr), "b"(a1), "c"(a2) : "memory");
    return ret;
}

static inline int32_t sc3(int32_t nr, int32_t a1, int32_t a2, int32_t a3)
{
    int32_t ret;
    __asm__ volatile("int $0x80"
                     : "=a"(ret)
                     : "a"(nr), "b"(a1), "c"(a2), "d"(a3)
                     : "memory");
    return ret;
}

static inline int32_t sc5(int32_t nr, int32_t a1, int32_t a2, int32_t a3,
                          int32_t a4, int32_t a5)
{
    int32_t ret;
    __asm__ volatile("int $0x80"
                     : "=a"(ret)
                     : "a"(nr), "b"(a1), "c"(a2), "d"(a3), "S"(a4), "D"(a5)
                     : "memory");
    return ret;
}

static void memzero(void *p, uint32_t n)
{
    uint8_t *b = (uint8_t *)p;
    for (uint32_t i = 0; i < n; i++) {
        b[i] = 0;
    }
}

static void puts_raw(const char *s)
{
    uint32_t n = 0;
    while (s[n]) {
        n++;
    }
    sc3(SYS_write, 1, (int32_t)s, (int32_t)n);
}

static void put_u32(uint32_t v)
{
    char buf[16];
    int i = 0;
    if (v == 0) {
        buf[i++] = '0';
    } else {
        char tmp[16];
        int j = 0;
        while (v > 0) {
            tmp[j++] = (char)('0' + (v % 10));
            v /= 10;
        }
        while (j > 0) {
            buf[i++] = tmp[--j];
        }
    }
    buf[i] = 0;
    puts_raw(buf);
}

static void put_hex(uint32_t v, int width)
{
    static const char hex[] = "0123456789abcdef";
    char buf[16];
    for (int i = width - 1; i >= 0; i--) {
        buf[i] = hex[v & 0xf];
        v >>= 4;
    }
    buf[width] = 0;
    puts_raw(buf);
}

static void msleep(uint32_t ms)
{
    struct timespec32 ts;
    ts.tv_sec = (int32_t)(ms / 1000);
    ts.tv_nsec = (int32_t)((ms % 1000) * 1000000);
    sc2(SYS_nanosleep, (int32_t)&ts, 0);
}

static uint32_t fnv1a_32(const uint8_t *data, uint32_t len)
{
    uint32_t h = 2166136261u;
    for (uint32_t i = 0; i < len; i++) {
        h ^= data[i];
        h *= 16777619u;
    }
    return h;
}

static void lba_to_msf(int32_t lba, uint8_t *m, uint8_t *s, uint8_t *f)
{
    lba += 150;
    *m = (uint8_t)((lba / 75) / 60);
    *s = (uint8_t)((lba / 75) % 60);
    *f = (uint8_t)(lba % 75);
}

static uint8_t pvd_buf[2048];
static uint8_t dae_buf[8 * CD_FRAMESIZE_RAW];

void _start(void)
{
    int32_t fd = sc3(SYS_open, (int32_t)"/dev/sr0", O_RDONLY | O_NONBLOCK, 0);
    int fails = 0;

    if (fd < 0) {
        puts_raw("FAIL: open(/dev/sr0) err=");
        put_u32((uint32_t)(-fd));
        puts_raw("\n");
        sc1(SYS_exit, 1);
    }

    /* 1. TOC */
    struct cdrom_tochdr hdr;
    memzero(&hdr, sizeof(hdr));
    int32_t rc = sc3(SYS_ioctl, fd, CDROMREADTOCHDR, (int32_t)&hdr);
    if (rc < 0) {
        puts_raw("FAIL: CDROMREADTOCHDR err=");
        put_u32((uint32_t)(-rc));
        puts_raw("\n");
        sc1(SYS_exit, 1);
    }
    puts_raw("TOC: first=");
    put_u32(hdr.cdth_trk0);
    puts_raw(" last=");
    put_u32(hdr.cdth_trk1);
    puts_raw("\n");

    int32_t first_audio_trk = -1;
    int32_t first_audio_lba = -1;
    int32_t first_data_trk = -1;

    for (uint32_t t = hdr.cdth_trk0; t <= hdr.cdth_trk1; t++) {
        struct cdrom_tocentry ent;
        memzero(&ent, sizeof(ent));
        ent.cdte_track = (uint8_t)t;
        ent.cdte_format = CDROM_LBA;
        rc = sc3(SYS_ioctl, fd, CDROMREADTOCENTRY, (int32_t)&ent);
        if (rc < 0) {
            puts_raw("FAIL: CDROMREADTOCENTRY trk=");
            put_u32(t);
            puts_raw("\n");
            fails++;
            continue;
        }
        int is_data = (ent.cdte_ctrl & CDROM_DATA_TRACK) != 0;
        puts_raw("  TRK ");
        put_u32(t);
        puts_raw(is_data ? " DATA  ctrl=0x" : " AUDIO ctrl=0x");
        put_hex(ent.cdte_ctrl, 1);
        puts_raw(" lba=");
        put_u32((uint32_t)ent.cdte_addr.lba);
        puts_raw("\n");
        if (!is_data && first_audio_trk < 0) {
            first_audio_trk = (int32_t)t;
            first_audio_lba = ent.cdte_addr.lba;
        }
        if (is_data && first_data_trk < 0) {
            first_data_trk = (int32_t)t;
        }
    }

    struct cdrom_tocentry leadout;
    memzero(&leadout, sizeof(leadout));
    leadout.cdte_track = CDROM_LEADOUT;
    leadout.cdte_format = CDROM_LBA;
    rc = sc3(SYS_ioctl, fd, CDROMREADTOCENTRY, (int32_t)&leadout);
    if (rc < 0) {
        puts_raw("FAIL: CDROMREADTOCENTRY(LEADOUT)\n");
        fails++;
    } else {
        puts_raw("  LEADOUT lba=");
        put_u32((uint32_t)leadout.cdte_addr.lba);
        puts_raw("\n");
    }

    /* 2. Data track ISO9660 PVD at LBA 16 */
    if (first_data_trk >= 0) {
        int32_t r = sc5(SYS_pread64, fd, (int32_t)pvd_buf, 2048, 16 * 2048, 0);
        if (r != 2048 || pvd_buf[1] != 'C' || pvd_buf[2] != 'D' ||
            pvd_buf[3] != '0' || pvd_buf[4] != '0' || pvd_buf[5] != '1') {
            puts_raw("FAIL: DATA LBA 16 PVD r=");
            put_u32((uint32_t)r);
            puts_raw("\n");
            fails++;
        } else {
            char vol[33];
            for (int i = 0; i < 32; i++) {
                vol[i] = (char)pvd_buf[40 + i];
            }
            vol[32] = 0;
            puts_raw("PASS: DATA LBA 16 ISO9660 PVD='");
            puts_raw(vol);
            puts_raw("'\n");
        }
    }

    /* 3. DAE via CDROMREADAUDIO (READ CD 0xBE) */
    if (first_audio_trk >= 0) {
        struct cdrom_read_audio ra;
        memzero(&ra, sizeof(ra));
        ra.addr.lba = first_audio_lba;
        ra.addr_format = CDROM_LBA;
        ra.nframes = 8;
        ra.buf = dae_buf;
        rc = sc3(SYS_ioctl, fd, CDROMREADAUDIO, (int32_t)&ra);
        if (rc < 0) {
            puts_raw("FAIL: CDROMREADAUDIO err=");
            put_u32((uint32_t)(-rc));
            puts_raw("\n");
            fails++;
        } else {
            uint32_t h = fnv1a_32(dae_buf, 8 * CD_FRAMESIZE_RAW);
            puts_raw("PASS: DAE lba=");
            put_u32((uint32_t)first_audio_lba);
            puts_raw(" nframes=8 fnv1a=0x");
            put_hex(h, 8);
            puts_raw("\n");
        }
    } else {
        puts_raw("FAIL: no audio track\n");
        fails++;
    }

    /* 4. MODE SENSE / MODE SELECT Page 0x0E volume */
    struct cdrom_volctrl vol;
    memzero(&vol, sizeof(vol));
    rc = sc3(SYS_ioctl, fd, CDROMVOLREAD, (int32_t)&vol);
    if (rc < 0 || vol.channel0 != 255 || vol.channel1 != 255) {
        puts_raw("FAIL: CDROMVOLREAD initial rc=");
        put_u32((uint32_t)(-rc));
        puts_raw(" L="); put_u32(vol.channel0);
        puts_raw(" R="); put_u32(vol.channel1);
        puts_raw("\n");
        fails++;
    } else {
        vol.channel0 = 128;
        vol.channel1 = 64;
        vol.channel2 = 0;
        vol.channel3 = 0;
        rc = sc3(SYS_ioctl, fd, CDROMVOLCTRL, (int32_t)&vol);
        if (rc < 0) {
            puts_raw("FAIL: CDROMVOLCTRL err=");
            put_u32((uint32_t)(-rc));
            puts_raw("\n");
            fails++;
        } else {
            struct cdrom_volctrl vol2;
            memzero(&vol2, sizeof(vol2));
            rc = sc3(SYS_ioctl, fd, CDROMVOLREAD, (int32_t)&vol2);
            if (rc < 0 || vol2.channel0 != 128 || vol2.channel1 != 64) {
                puts_raw("FAIL: vol readback L=");
                put_u32(vol2.channel0);
                puts_raw(" R=");
                put_u32(vol2.channel1);
                puts_raw("\n");
                fails++;
            } else {
                puts_raw("PASS: MODE SELECT/SENSE 0x0E vol=128,64\n");
            }
        }
        vol.channel0 = 255;
        vol.channel1 = 255;
        sc3(SYS_ioctl, fd, CDROMVOLCTRL, (int32_t)&vol);
    }

    /* 5. Analog PLAY AUDIO MSF + SUBCHNL + PAUSE + RESUME + COMPLETED */
    if (first_audio_trk >= 0) {
        struct cdrom_msf msf;
        int32_t play_start = first_audio_lba + 750;
        int32_t play_end = play_start + 75;
        if (play_end > leadout.cdte_addr.lba) {
            play_start = first_audio_lba;
            play_end = first_audio_lba + 75;
        }
        lba_to_msf(play_start, &msf.cdmsf_min0, &msf.cdmsf_sec0, &msf.cdmsf_frame0);
        lba_to_msf(play_end, &msf.cdmsf_min1, &msf.cdmsf_sec1, &msf.cdmsf_frame1);

        rc = sc3(SYS_ioctl, fd, CDROMPLAYMSF, (int32_t)&msf);
        if (rc < 0) {
            puts_raw("FAIL: CDROMPLAYMSF err=");
            put_u32((uint32_t)(-rc));
            puts_raw("\n");
            fails++;
        } else {
            struct cdrom_subchnl sc;
            memzero(&sc, sizeof(sc));
            sc.cdsc_format = CDROM_LBA;
            sc3(SYS_ioctl, fd, CDROMSUBCHNL, (int32_t)&sc);
            int32_t lba0 = sc.cdsc_absaddr.lba;
            puts_raw("SUBCHNL play0: status=0x");
            put_hex(sc.cdsc_audiostatus, 2);
            puts_raw(" trk="); put_u32(sc.cdsc_trk);
            puts_raw(" idx="); put_u32(sc.cdsc_ind);
            puts_raw(" abs="); put_u32((uint32_t)lba0);
            puts_raw("\n");
            if (sc.cdsc_audiostatus != CDROM_AUDIO_PLAYING) {
                puts_raw("FAIL: expected PLAYING\n");
                fails++;
            }

            msleep(350);
            memzero(&sc, sizeof(sc));
            sc.cdsc_format = CDROM_LBA;
            sc3(SYS_ioctl, fd, CDROMSUBCHNL, (int32_t)&sc);
            puts_raw("SUBCHNL play1: status=0x");
            put_hex(sc.cdsc_audiostatus, 2);
            puts_raw(" abs="); put_u32((uint32_t)sc.cdsc_absaddr.lba);
            puts_raw("\n");
            if (sc.cdsc_absaddr.lba <= lba0) {
                puts_raw("FAIL: LBA did not advance\n");
                fails++;
            }

            sc3(SYS_ioctl, fd, CDROMPAUSE, 0);
            memzero(&sc, sizeof(sc));
            sc.cdsc_format = CDROM_LBA;
            sc3(SYS_ioctl, fd, CDROMSUBCHNL, (int32_t)&sc);
            puts_raw("SUBCHNL pause: status=0x");
            put_hex(sc.cdsc_audiostatus, 2);
            puts_raw("\n");
            if (sc.cdsc_audiostatus != CDROM_AUDIO_PAUSED) {
                puts_raw("FAIL: expected PAUSED\n");
                fails++;
            }

            sc3(SYS_ioctl, fd, CDROMRESUME, 0);
            memzero(&sc, sizeof(sc));
            sc.cdsc_format = CDROM_LBA;
            sc3(SYS_ioctl, fd, CDROMSUBCHNL, (int32_t)&sc);
            if (sc.cdsc_audiostatus != CDROM_AUDIO_PLAYING) {
                puts_raw("FAIL: expected PLAYING after resume\n");
                fails++;
            }

            msleep(1200);
            memzero(&sc, sizeof(sc));
            sc.cdsc_format = CDROM_LBA;
            sc3(SYS_ioctl, fd, CDROMSUBCHNL, (int32_t)&sc);
            puts_raw("SUBCHNL done0: status=0x");
            put_hex(sc.cdsc_audiostatus, 2);
            puts_raw("\n");
            if (sc.cdsc_audiostatus != CDROM_AUDIO_COMPLETED) {
                puts_raw("FAIL: expected COMPLETED (0x13)\n");
                fails++;
            }

            memzero(&sc, sizeof(sc));
            sc.cdsc_format = CDROM_LBA;
            sc3(SYS_ioctl, fd, CDROMSUBCHNL, (int32_t)&sc);
            puts_raw("SUBCHNL done1: status=0x");
            put_hex(sc.cdsc_audiostatus, 2);
            puts_raw("\n");
            if (sc.cdsc_audiostatus != CDROM_AUDIO_NO_STATUS) {
                puts_raw("FAIL: expected NO_STATUS (0x15)\n");
                fails++;
            }
        }
    }

    sc1(SYS_close, fd);
    puts_raw("SUMMARY: fails=");
    put_u32((uint32_t)fails);
    puts_raw("\n");
    sc1(SYS_exit, fails ? 1 : 0);
}
