// The little that the sound chips in this folder expect around them.  They are from MAME, in the
// form that libvgm gave them; their #include lines were replaced by this file.
#ifndef CHIPISIZER_MAME_SOUND_SHIM_H
#define CHIPISIZER_MAME_SOUND_SHIM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef uint8_t UINT8;
typedef int8_t INT8;
typedef uint16_t UINT16;
typedef int16_t INT16;
typedef uint32_t UINT32;
typedef int32_t INT32;
typedef uint64_t UINT64;
typedef int64_t INT64;
typedef INT32 DEV_SMPL;
#define INLINE static inline

typedef struct { void* chipInf; } DEV_DATA; // the first member of each chip
typedef struct {
    UINT32 emuCore;
    UINT8 srMode, flags;
    UINT32 clock, smplRate;
} DEV_GEN_CFG;

typedef struct DEV_DEF DEV_DEF;
typedef struct DEV_DECL DEV_DECL;
typedef struct {
    DEV_DATA* dataPtr;
    UINT32 sampleRate;
    const DEV_DEF* devDef;
} DEV_INFO;
typedef struct { UINT32 devCount; UINT8 devIDs[1]; } DEVLINK_IDS;

typedef void (*DEVCB_SRATE_CHG)(void*, UINT32);
typedef void (*DEVCB_LOG)(void*, void*, UINT8, const char*);
typedef UINT8 (*DEVFUNC_START)(const DEV_GEN_CFG*, DEV_INFO*);
typedef void (*DEVFUNC_CTRL)(void*);
typedef void (*DEVFUNC_UPDATE)(void*, UINT32, DEV_SMPL**);
typedef void (*DEVFUNC_OPTMASK)(void*, UINT32);

typedef struct {
    UINT8 funcType, rwType;
    UINT16 user;
    void* funcPtr;
} DEVDEF_RWFUNC;
enum {
    RWF_WRITE = 0, RWF_READ = 1, RWF_QUICKWRITE = 2, RWF_REGISTER = 0, RWF_MEMORY = 0x10,
    RWF_CLOCK = 0x80, RWF_SRATE = 0x82, RWF_VOLUME = 0x84, RWF_CHN_MUTE = 0x90, RWF_CHN_PAN = 0x92,
    DEVRW_A8D8 = 0x11, DEVRW_A8D16 = 0x12, DEVRW_A16D8 = 0x21, DEVRW_A16D16 = 0x22,
    DEVRW_BLOCK = 0x80, DEVRW_MEMSIZE = 0x81, DEVRW_VALUE = 0, DEVRW_ALL = 1
};
struct DEV_DEF {
    const char* name;
    const char* author;
    UINT32 coreID;
    DEVFUNC_START Start;
    DEVFUNC_CTRL Stop, Reset;
    DEVFUNC_UPDATE Update;
    DEVFUNC_OPTMASK SetOptionBits, SetMuteMask;
    void (*SetPanning)(void*, const INT16*);
    void (*SetSRateChgCB)(void*, DEVCB_SRATE_CHG, void*);
    void (*SetLogCB)(void*, DEVCB_LOG, void*);
    UINT8 (*LinkDevice)(void*, UINT8, const DEV_INFO*);
    const DEVDEF_RWFUNC* rwFuncs;
};
struct DEV_DECL {
    UINT8 deviceID;
    const char* (*name)(const DEV_GEN_CFG*);
    UINT16 (*channelCount)(const DEV_GEN_CFG*);
    const char** (*channelNames)(const DEV_GEN_CFG*);
    const DEVLINK_IDS* (*linkDevIDs)(const DEV_GEN_CFG*);
    const DEV_DEF* cores[2];
};
enum { FCC_MAME = 1, FCC_CTR_ = 2 };
enum {
    DEVID_C140 = 1, DEVID_C219, DEVID_C352, DEVID_ES5503, DEVID_GA20, DEVID_K007232, DEVID_K051649, DEVID_K053260,
    DEVID_K054539, DEVID_MSM6258, DEVID_MSM6295, DEVID_POKEY, DEVID_SEGAPCM, DEVID_X1_010, DEVID_YMW258, DEVID_YMZ280B,
    DEVID_uPD7759
};
enum { DEVRI_SRMODE_NATIVE = 0, DEVRI_SRMODE_CUSTOM = 1, DEVRI_SRMODE_HIGHEST = 2 };
#define SRATE_CUSTOM_HIGHEST(mode, rate, custom) \
    if ((mode) == DEVRI_SRMODE_CUSTOM || ((mode) == DEVRI_SRMODE_HIGHEST && (rate) < (custom))) (rate) = (custom);
#define CHP_GET_INF_PTR(info) (((DEV_DATA*)(info))->chipInf)

INLINE void INIT_DEVINF(DEV_INFO* info, DEV_DATA* data, UINT32 rate, const DEV_DEF* def) {
    info->dataPtr = data;
    info->sampleRate = rate;
    info->devDef = def;
}
INLINE UINT32 pow2_mask(UINT32 size) {
    UINT32 mask = 0;
    while (mask + 1u < size && mask != 0xFFFFFFFFu) mask = mask << 1 | 1u;
    return mask;
}
INLINE UINT32 ceil_pow2(UINT32 size) { return size == 0 ? 0 : pow2_mask(size) + 1u; }

// No messages
typedef struct { int nothing; } DEV_LOGGER;
enum { DEVLOG_ERROR = 1, DEVLOG_WARN, DEVLOG_INFO, DEVLOG_DEBUG, DEVLOG_TRACE };
#define emu_logf(...) ((void)0)
#define logerror(...) ((void)0)
#define dev_logger_set(...) ((void)0)

// A counter with 32 bits after the point
typedef struct { UINT64 inc, val; } RATIO_CNTR;
#define RC_SHIFT 32
INLINE void RC_SET_RATIO(RATIO_CNTR* c, UINT32 mul, UINT32 div) { c->inc = (((UINT64)mul << 32) + div / 2) / div; }
INLINE void RC_SET_INC(RATIO_CNTR* c, double by) { c->inc = (UINT64)(4294967296.0 * by + 0.5); }
INLINE void RC_STEP(RATIO_CNTR* c) { c->val += c->inc; }
INLINE UINT32 RC_GET_VAL(const RATIO_CNTR* c) { return (UINT32)(c->val >> 32); }
INLINE void RC_SET_VAL(RATIO_CNTR* c, UINT32 val) { c->val = (UINT64)val << 32; }
INLINE void RC_RESET(RATIO_CNTR* c) { c->val = 0; }
INLINE void RC_RESET_PRESTEP(RATIO_CNTR* c) { c->val = ((UINT64)1 << 32) - c->inc; }
INLINE void RC_MASK(RATIO_CNTR* c) { c->val &= 0xFFFFFFFFu; }
INLINE void RC_VAL_INC(RATIO_CNTR* c) { c->val += (UINT64)1 << 32; }
INLINE void RC_VAL_DEC(RATIO_CNTR* c) { c->val -= (UINT64)1 << 32; }

// What the chips tell each other and the player
enum { C140_TYPE_SYSTEM2 = 0, C140_TYPE_SYSTEM21 = 1, C140_TYPE_LINEAR = 3 };
enum { OPT_C352_MUTE_REAR = 1, OPT_GA20_INTERPOLATE = 1, OPT_MSM6258_FORCE_12BIT = 1 };
enum { OPT_GB_DMG_NO_WAVE_CORRUPT = 2, OPT_GB_DMG_NO_DC_OFFSET = 4, OPT_GB_DMG_HIGHPASS = 8, OPT_GB_DMG_LEGACY_MODE = 0x80 };
enum { K054539_RESET_FLAGS = 0, K054539_REVERSE_STEREO = 1, K054539_DISABLE_REVERB = 2, K054539_UPDATE_AT_KEYON = 4 };
enum { MSM6258_DIV_1024 = 0, MSM6258_DIV_768, MSM6258_DIV_512, MSM6258_ADPCM_3B = 3, MSM6258_ADPCM_4B = 4,
       MSM6258_OUT_10B = 10, MSM6258_OUT_12B = 12 };
enum { SEGAPCM_BANK_256 = 11, SEGAPCM_BANK_512 = 12, SEGAPCM_BANK_12M = 13, SEGAPCM_BANK_MASK7 = 0x70,
       SEGAPCM_BANK_MASKF = 0xF0, SEGAPCM_BANK_MASKF8 = 0xF8 };
enum { SN76496_W_REG = 0, SN76496_W_GGST = 1 };
typedef struct { DEV_GEN_CFG _genCfg; UINT8 divider, adpcmBits, outputBits; } MSM6258_CFG;
typedef struct { DEV_GEN_CFG _genCfg; UINT8 bnkshift, bnkmask; } SEGAPCM_CFG;
typedef struct {
    DEV_GEN_CFG _genCfg;
    UINT16 noiseTaps;
    UINT8 shiftRegWidth, negate, clkDiv, ncrPSG, segaPSG, stereo;
    void* t6w28_tone;
} SN76496_CFG;
typedef void (*SAMPLE_END_CB)(void* param, int channel);
typedef struct { INT16 signal, step; const INT8* index_shift; const INT16* diff_lookup; } oki_adpcm_state;
oki_adpcm_state* oki_adpcm_create(const INT8* shift, const INT16* lookup);
void oki_adpcm_destroy(oki_adpcm_state*);
void oki_adpcm_init(oki_adpcm_state*, const INT8* shift, const INT16* lookup);
void oki_adpcm_reset(oki_adpcm_state*);
INT16 oki_adpcm_clock(oki_adpcm_state*, UINT8 nibble);

extern const DEV_DECL sndDev_C140, sndDev_C219, sndDev_C352, sndDev_ES5503, sndDev_GA20, sndDev_K007232, sndDev_K051649,
    sndDev_K053260, sndDev_K054539, sndDev_MSM6258, sndDev_MSM6295, sndDev_Pokey, sndDev_SegaPCM, sndDev_X1_010,
    sndDev_YMW258, sndDev_YMZ280B, sndDev_uPD7759;
extern DEV_DEF devDef_C6280_MAME, devDef_GB_MAME, devDef_QSound_MAME, devDef_RF5C68_MAME, devDef_SAA1099_MAME, devDef_SN76496_MAME;

#ifdef __cplusplus
}
#endif

#endif
