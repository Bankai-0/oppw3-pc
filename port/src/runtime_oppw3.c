/* One Piece: Pirate Warriors 3 (CUSA01742): the imports the shared runtime does not provide.
 * Matched by NID because import_names.inc only lists the names other games import. */
#include "runtime.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NP_SIGNED_OUT ((int32_t)0x80550006)
#define NO_CONTENT ((int32_t)0x80D90005)
#define ULT_BUSY ((int32_t)0x80810007)
#define ULT_STATE ((int32_t)0x80810006)

/* runtime_oppw3_audiodec.c */
ABI int32_t oppw3_audiodec_create(void *ctrl, uint32_t codec);
ABI int32_t oppw3_audiodec_decode(int32_t handle, void *ctrl);
ABI int32_t oppw3_audiodec_delete(int32_t handle);
ABI int32_t oppw3_audiodec_clear(int32_t handle);

static ABI int32_t ok(void) { return 0; }
static ABI int32_t np_offline(void) { return NP_SIGNED_OUT; }
static ABI int32_t no_content(void) { return NO_CONTENT; }
static ABI int32_t dialog_finished(void) { return 3; }
static ABI int32_t write_zero_u32(uint64_t unused, uint32_t *out) { (void)unused; if (out) *out = 0; return 0; }
static ABI int32_t write_zero_u32_first(uint32_t *out) { if (out) *out = 0; return 0; }

/* ---- reuse the shared runtime's implementations ---- */
typedef ABI int32_t (*ThreadCreateFn)(void **, void *, void *, void *, const char *);
typedef ABI int32_t (*ThreadJoinFn)(void *, void **);
typedef ABI int32_t (*TwoArgFn)(void *, uint64_t);
typedef ABI int32_t (*OneArgFn)(void *);
typedef ABI int32_t (*Ngs2CreateFn)(const void *, const void *, void **);

static uintptr_t shared(const char *scoped_nid) {
    uintptr_t f = runtime_resolve(scoped_nid, 0);
    if (!f) { fprintf(stderr, "STOP: OPPW3 runtime needs %s from the shared runtime\n", scoped_nid); exit(21); }
    return f;
}

static ABI int32_t attr_set_stack(void *attr, void *address, uint64_t size) {
    (void)address;   /* the thread gets a host stack of the requested size */
    return ((TwoArgFn)shared("UTXzJbWhhTE#libkernel"))(attr, size);
}
static ABI int32_t cond_signal_to(void *cond, void *thread) {
    (void)thread;    /* waking every waiter is allowed: waits may return spuriously */
    return ((OneArgFn)shared("JGgj7Uvrl+A#libkernel"))(cond);
}

/* ---- libSceUlt: each user-level thread runs as its own guest thread ---- */
typedef ABI int32_t (*UltEntry)(uint64_t);
typedef struct { void *thread; UltEntry entry; uint64_t argument; int32_t status; int done; } Ult;

static ABI void *ult_trampoline(void *p) {
    Ult *u = p;
    u->status = u->entry(u->argument);
    __atomic_store_n(&u->done, 1, __ATOMIC_RELEASE);
    return NULL;
}
static ABI uint64_t ult_work_area(uint32_t max_ulthreads, uint32_t workers) { (void)max_ulthreads; (void)workers; return 0x4000; }
static ABI int32_t ult_create(Ult **handle, const char *name, UltEntry entry, uint64_t argument) {
    if (!handle || !entry) return ULT_STATE;
    Ult *u = calloc(1, sizeof(*u));
    if (!u) return ULT_STATE;
    u->entry = entry; u->argument = argument; *handle = u;
    ThreadCreateFn create = (ThreadCreateFn)shared("6UgtwV+0zb4#libkernel");
    return create(&u->thread, NULL, (void *)ult_trampoline, u, name ? name : "ulthread");
}
static ABI int32_t ult_join(Ult **handle, int32_t *status) {
    Ult *u = handle ? *handle : NULL;
    if (!u) return ULT_STATE;
    void *result = NULL;
    ((ThreadJoinFn)shared("onNY9Byn-W8#libkernel"))(u->thread, &result);
    if (status) *status = u->status;
    *handle = NULL; free(u);
    return 0;
}
static ABI int32_t ult_try_join(Ult **handle, int32_t *status) {
    Ult *u = handle ? *handle : NULL;
    if (!u) return ULT_STATE;
    if (!__atomic_load_n(&u->done, __ATOMIC_ACQUIRE)) return ULT_BUSY;
    return ult_join(handle, status);
}

/* ---- NGS2: the non-allocator entry points of the shared silent implementation ---- */
typedef struct { void *host_buffer; uint64_t host_size; uintptr_t reserved[5]; uintptr_t user_data; } BufferInfo;
static ABI int32_t ngs2_system_query(const void *option, BufferInfo *info) {
    (void)option;
    if (info) { memset(info, 0, sizeof(*info)); info->host_size = 0x10000; }
    return 0;
}
static ABI int32_t ngs2_system_create_plain(const void *option, const BufferInfo *buffer, void **out) {
    (void)buffer;   /* the mixer allocates for itself; its second argument is an allocator, so pass none */
    return ((Ngs2CreateFn)shared("mPYgU4oYpuY#libSceNgs2"))(option, NULL, out);
}
typedef ABI int32_t (*Ngs2StateFn)(uintptr_t, void *, uint64_t);
static ABI int32_t ngs2_state_flags(uintptr_t voice, uint32_t *flags) {
    uint8_t state[0x60] = {0};
    int32_t result = ((Ngs2StateFn)shared("-TOuuAQ-buE#libSceNgs2"))(voice, state, sizeof(state));
    if (flags) memcpy(flags, state, 4);   /* bit 0: the voice is still in use */
    return result;
}

static const struct { const char *name; void *function; } exports[] = {
    {"BIkMmUfNKWM#libSceNpTus", (void *)np_offline}, /* sceNpTusCreateNpTitleCtx */
    {"H3uq7x0sZOI#libSceNpTus", (void *)np_offline}, /* sceNpTusDeleteNpTitleCtx */
    {"3bh2aBvvmvM#libSceNpTus", (void *)np_offline}, /* sceNpTusCreateRequest */
    {"G68xdfQuiyU#libSceNpTus", (void *)np_offline}, /* sceNpTusSetDataAsync */
    {"uHtKS5V1T5k#libSceNpTus", (void *)np_offline}, /* sceNpTusGetDataAsync */
    {"5J9GGMludxY#libSceNpTus", (void *)np_offline}, /* sceNpTusSetMultiSlotVariableAsync */
    {"bcPB2rnhQqo#libSceNpTus", (void *)np_offline}, /* sceNpTusGetMultiSlotVariableAsync */
    {"t7b6dmpQNiI#libSceNpTus", (void *)np_offline}, /* sceNpTusPollAsync */
    {"CcIH40dYS88#libSceNpTus", (void *)np_offline}, /* sceNpTusDeleteRequest */
    {"3rHWaV-1KC4#libSceAppContent", (void *)ok}, /* sceAppContentAddcontUnmount */
    {"VANhIWcqYak#libSceAppContent", (void *)no_content}, /* sceAppContentAddcontMount */
    {"kvYEw2lBndk#libSceGameLiveStreaming", (void *)ok}, /* sceGameLiveStreamingInitialize */
    {"-EHnU68gExU#libSceGameLiveStreaming", (void *)ok}, /* sceGameLiveStreamingPermitServerSideRecording */
    {"MLvYI86FFAo#libSceGameLiveStreaming", (void *)ok}, /* sceGameLiveStreamingSetStandbyScreenResource */
    {"K0QxEbD7q+c#libSceGameLiveStreaming", (void *)ok}, /* sceGameLiveStreamingPermitLiveStreaming */
    {"dWM80AX39o4#libSceGameLiveStreaming", (void *)ok}, /* sceGameLiveStreamingEnableLiveStreaming */
    {"9yK6Fk8mKOQ#libSceGameLiveStreaming", (void *)ok}, /* sceGameLiveStreamingTerminate */
    {"CoPMx369EqM#libSceGameLiveStreaming", (void *)write_zero_u32_first}, /* sceGameLiveStreamingGetCurrentStatus */
    {"yeQKjHETi40#libSceGameLiveStreaming", (void *)write_zero_u32_first}, /* sceGameLiveStreamingGetSocialFeedbackMessagesCount */
    {"PMx7N4WqNdo#libSceGameLiveStreaming", (void *)ok}, /* sceGameLiveStreamingGetSocialFeedbackMessages */
    {"QmQYwQ7OTJI#libSceGameLiveStreaming", (void *)ok}, /* sceGameLiveStreamingSetInvitationSessionId */
    {"-Q1-u1a7p0g#libScePlayGo", (void *)ok}, /* scePlayGoPrefetch */
    {"isruqthpYcw#libSceSharePlay", (void *)ok}, /* sceSharePlayInitialize */
    {"UaLjloJinow#libSceSharePlay", (void *)ok}, /* sceSharePlayTerminate */
    {"co2NCj--pnc#libSceSharePlay", (void *)ok}, /* sceSharePlaySetProhibition */
    {"lUoqwTQu4Go#libSceUserService", (void *)write_zero_u32}, /* sceUserServiceGetUserColor */
    {"ocHtyBwHfys#libSceWebBrowserDialog", (void *)ok}, /* sceWebBrowserDialogTerminate */
    {"h1dR-t5ISgg#libSceWebBrowserDialog", (void *)ok}, /* sceWebBrowserDialogUpdateStatus */
    {"V2u3WLrwh64#libSceUlt", (void *)ok}, /* _sceUltUlthreadRuntimeOptParamInitialize */
    {"grs2pbc2awM#libSceUlt", (void *)ult_work_area}, /* sceUltUlthreadRuntimeGetWorkAreaSize */
    {"jw9FkZBXo-g#libSceUlt", (void *)ok}, /* _sceUltUlthreadRuntimeCreate */
    {"DsW+3FTXL0Q#libSceUlt", (void *)ult_try_join}, /* sceUltUlthreadTryJoin */
    {"gCeAI57LGgI#libSceUlt", (void *)ult_join}, /* sceUltUlthreadJoin */
    {"-gxcs521SvA#libSceUlt", (void *)ok}, /* sceUltUlthreadRuntimeDestroy */
    {"znI3q8S7KQ4#libSceUlt", (void *)ult_create}, /* _sceUltUlthreadCreate */
    {"hZIg1EWGsHM#libSceUlt", (void *)ok}, /* sceUltInitialize */
    {"d-kSG2fLrvI#libSceUlt", (void *)ok}, /* sceUltFinalize */
    {"Fc8qxlKINYQ#libSceVideoRecording", (void *)ok}, /* sceVideoRecordingSetInfo */
    {"G7KlmIYFIZc#libSceScreenShot", (void *)ok}, /* sceScreenShotSetParam */
    {"tIYf0W5VTi8#libSceScreenShot", (void *)ok}, /* sceScreenShotDisable */
    {"ahHhOf+QNkQ#libSceScreenShot", (void *)ok}, /* sceScreenShotSetOverlayImage */
    {"2xxUtuC-RzE#libSceScreenShot", (void *)ok}, /* sceScreenShotEnable */
    {"r42bWcQbtZY#libSceNpCommerce", (void *)ok}, /* sceNpCommerceDialogGetResult */
    {"Bvn74vj6oLo#libkernel", (void *)attr_set_stack}, /* scePthreadAttrSetstack */
    {"o69RpYO-Mu0#libkernel", (void *)cond_signal_to}, /* scePthreadCondSignalto */
    {"KC+GnHzrK2o#libSceNpMatching2", (void *)np_offline}, /* sceNpMatching2GetRoomMemberIdListLocal */
    {"opDpl74pi2E#libSceNpMatching2", (void *)np_offline}, /* sceNpMatching2SendRoomChatMessage */
    {"Iw2h0Jrrb5U#libSceNpMatching2", (void *)np_offline}, /* sceNpMatching2SendRoomMessage */
    {"m1DfNRstkSQ#libSceNpScore", (void *)np_offline}, /* sceNpScorePollAsync */
    {"1gL5PwYzrrw#libSceNpScore", (void *)np_offline}, /* sceNpScoreRecordGameDataAsync */
    {"qW9M0bQ-Zx0#libSceNpScore", (void *)np_offline}, /* sceNpScoreCreateTitleCtx */
    {"ANJssPz3mY0#libSceNpScore", (void *)np_offline}, /* sceNpScoreRecordScoreAsync */
    {"Rd27dqUFZV8#libSceNpScore", (void *)np_offline}, /* sceNpScoreGetRankingByNpIdAsync */
    {"rShmqXHwoQE#libSceNpScore", (void *)np_offline}, /* sceNpScoreGetRankingByRangeAsync */
    {"9+g9iOq+7kg#libSceInvitationDialog", (void *)dialog_finished}, /* sceInvitationDialogUpdateStatus */
    {"B6HVJtDYxEE#libSceInvitationDialog", (void *)ok}, /* sceInvitationDialogTerminate */
    {"XvA5KS56wcs#libSceInvitationDialog", (void *)ok}, /* sceInvitationDialogInitialize */
    {"0zU0G+wiVLA#libSceInvitationDialog", (void *)ok}, /* sceInvitationDialogOpen */
    {"8XKR6wa64iQ#libSceInvitationDialog", (void *)ok}, /* sceInvitationDialogGetResult */
    {"pFzhpCMlJXQ#libSceNpMatching2", (void *)np_offline}, /* sceNpMatching2AbortContextStart */
    {"twVupeaYYrk#libSceNpMatching2", (void *)np_offline}, /* sceNpMatching2SignalingGetConnectionInfo */
    {"uBESzz4CQws#libSceNpMatching2", (void *)ok}, /* sceNpMatching2RegisterRoomMessageCallback */
    {"hhy8+oecGac#libSceNpTus", (void *)np_offline}, /* sceNpTusCreateTitleCtx */
    {"2eq1bMwgZYo#libSceNpTus", (void *)np_offline}, /* sceNpTusAbortRequest */
    {"0cBgduPRR+M#libSceNetCtl", (void *)write_zero_u32}, /* sceNetCtlGetResult */
    {"9kPCz7Or+1Y#libSceSystemService", (void *)ok}, /* sceSystemServiceReenableMusicPlayer */
    {"h5jSB2QIDV0#libSceAudiodec", (void *)ok}, /* sceAudiodecTermLibrary */
    {"VjhsmxpcezI#libSceAudiodec", (void *)ok}, /* sceAudiodecInitLibrary */
    {"WCayTgob7-o#libSceNgs2", (void *)ok}, /* sceNgs2VoiceGetPortInfo */
    {"jjBVvPN9964#libSceNgs2", (void *)ok}, /* sceNgs2VoiceGetMatrixInfo */
    {"pgFAiLR5qT4#libSceNgs2", (void *)ngs2_system_query}, /* sceNgs2SystemQueryBufferSize */
    {"koBbCMvOKWw#libSceNgs2", (void *)ngs2_system_create_plain}, /* sceNgs2SystemCreate */
    {"gThZqM5PYlQ#libSceNgs2", (void *)ok}, /* sceNgs2SystemLock */
    {"JXRC5n0RQls#libSceNgs2", (void *)ok}, /* sceNgs2SystemUnlock */
    {"rEh728kXk3w#libSceNgs2", (void *)ngs2_state_flags}, /* sceNgs2VoiceGetStateFlags */
    {"Tp+ZEy69mLk#libSceAudiodec", (void *)oppw3_audiodec_delete}, /* sceAudiodecDeleteDecoder */
    {"O3f1sLMWRvs#libSceAudiodec", (void *)oppw3_audiodec_create}, /* sceAudiodecCreateDecoder */
    {"KHXHMDLkILw#libSceAudiodec", (void *)oppw3_audiodec_decode}, /* sceAudiodecDecode */
    {"6Vf9WTLDoss#libSceAudiodec", (void *)oppw3_audiodec_clear}, /* sceAudiodecClearContext */
};
uintptr_t runtime_oppw3_resolve(const char *name) {
    for (size_t i = 0; i < sizeof(exports) / sizeof(*exports); ++i)
        if (!strcmp(name, exports[i].name)) return (uintptr_t)exports[i].function;
    return 0;
}
