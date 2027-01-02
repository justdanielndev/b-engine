#ifndef ENGINE_ENGINE_H_
#define ENGINE_ENGINE_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ENGINE_EXPORT __attribute__((visibility("default")))
#define ENGINE_VERSION 1

typedef uint64_t EngineTab;
typedef uint64_t EngineRequest;

typedef struct {
  const char* _Nullable bytes;
  size_t length;
} EngineText;

typedef enum : uint32_t {
  EngineAddress = 1 << 0,
  EngineTitle = 1 << 1,
  EngineLoading = 1 << 2,
  EngineSecurity = 1 << 3,
  EngineAudio = 1 << 4,
  EngineColor = 1 << 5,
  EngineIcon = 1 << 6,
  EngineHover = 1 << 7,
  EngineFullscreen = 1 << 8,
  EngineCrash = 1 << 9,
  EngineMatches = 1 << 10,
  EngineProblem = 1 << 11,
  EngineShield = 1 << 12,
  EnginePopup = 1 << 13,
  EngineBadge = 1 << 14,
  EngineHistory = 1 << 15,
  EngineProgress = 1 << 16,
  EngineCapture = 1 << 17,
  EngineMedia = 1 << 18,
  EngineStuck = 1 << 19,
  EngineAttention = 1 << 20,
  EngineCertificate = 1 << 21,
  EngineProcess = 1 << 22,
  EngineTaken = 1 << 23,
  EnginePainted = 1 << 24,
  EngineMotion = 1 << 25,
  EngineSize = 1 << 26,
  EnginePicked = 1 << 27,
  EngineCopied = 1 << 28,
  EngineRefused = 1 << 29,
  EngineTip = 1 << 30,
} EngineChange;

typedef enum : uint32_t {
  EngineIsLoading = 1 << 0,
  EngineCanGoBack = 1 << 1,
  EngineCanGoForward = 1 << 2,
  EngineIsSecure = 1 << 3,
  EngineIsAudible = 1 << 4,
  EngineIsMuted = 1 << 5,
  EngineIsFullscreen = 1 << 6,
  EngineIsCrashed = 1 << 7,
  EngineIsPrivate = 1 << 8,
  EngineIsUnloaded = 1 << 9,
  EngineIsStuck = 1 << 10,
  EngineUsesCamera = 1 << 11,
  EngineUsesMicrophone = 1 << 12,
  EngineIsSharing = 1 << 13,
  EngineIsShared = 1 << 14,
  EngineIsFloating = 1 << 15,
  EngineIsJoined = 1 << 16,
  EngineCanReopen = 1 << 17,
  EngineIsRouted = 1 << 18,
  EngineIsAddon = 1 << 19,
  EngineLacksKeys = 1 << 20,
  EngineIsKept = 1 << 21,
  EngineIsFrozen = 1 << 22,
  EngineGuards = 1 << 23,
  EngineIsGlass = 1 << 24,
} EngineState;

typedef enum : uint32_t {
  EngineBack,
  EngineForward,
  EngineReload,
  EngineStop,
  EngineShow,
  EngineHide,
  EngineFreeze,
  EngineUnload,
  EngineMute,
  EngineUnmute,
  EngineExitFullscreen,
  EngineFocus,
  EngineCopy,
  EngineCut,
  EnginePaste,
  EngineSelectAll,
  EngineLeave,
  EngineUndo,
  EngineRedo,
  EngineDelete,
  EnginePastePlain,
  EngineViewSource,
  EngineKill,
  EngineStopCapture,
  EnginePlay,
  EnginePause,
  EngineNext,
  EnginePrevious,
  EnginePopOut,
  EnginePopIn,
  EngineKept,
} EngineAction;

typedef enum : uint32_t {
  EngineCopyImage,
  EngineSaveImage,
  EngineCopyFrame,
  EngineLoop,
  EngineUnloop,
  EngineShowControls,
  EngineHideControls,
  EngineFloat,
} EngineMenuAction;

typedef enum : uint32_t {
  EngineOnPage,
  EngineOnImage,
  EngineOnVideo,
  EngineOnAudio,
  EngineOnCanvas,
  EngineOnFile,
} EngineMenuKind;

typedef enum : uint32_t {
  EngineCanUndo = 1 << 0,
  EngineCanRedo = 1 << 1,
  EngineCanCut = 1 << 2,
  EngineCanCopy = 1 << 3,
  EngineCanPaste = 1 << 4,
  EngineCanDelete = 1 << 5,
  EngineCanSelectAll = 1 << 6,
  EngineCanPastePlain = 1 << 7,
  EngineCanLoop = 1 << 8,
  EngineCanShowControls = 1 << 9,
  EngineCanFloat = 1 << 10,
  EngineLoops = 1 << 11,
  EngineShowsControls = 1 << 12,
  EngineFloats = 1 << 13,
} EngineMenuCan;

typedef enum : uint32_t {
  EngineInFront,
  EngineBehind,
  EngineInWindow,
  EngineInPopup,
  EngineInFloat,
  EngineInAddon,
} EnginePlace;

typedef struct {
  EnginePlace place;
  bool clicked;
  int32_t x;
  int32_t y;
  int32_t width;
  int32_t height;
} EngineOpening;

typedef enum : uint32_t {
  EngineSwipeBegin,
  EngineSwipeMove,
  EngineSwipeEnd,
  EngineSwipeCancel,
} EngineSwipe;

typedef enum : uint32_t {
  EngineAskPermission,
  EngineAskAlert,
  EngineAskConfirm,
  EngineAskPrompt,
  EngineAskLeave,
  EngineAskFiles,
  EngineAskDownload,
  EngineAskApp,
  EngineAskSignIn,
  EngineAskScreen,
  EngineAskPasskey,
  EngineAskAccount,
  EngineAskPin,
  EngineAskSuggest,
  EngineAskTrust,
  EngineAskIdentity,
  EngineAskPlain,
  EngineAskRepost,
  EngineAskHandler,
  EngineAskFolder,
  EngineAskListen,
  EngineAskShare,
  EngineAskDevice,
  EngineAskChoice,
  EngineAskPassword,
  EngineAskSavePassword,
  EngineAskProvider,
  EngineAskProviderLogin,
  EngineAskPush,
  EngineAskDanger,
  EngineAskAddon,
  EngineAskAway,
  EngineAskProgram,
  EngineAskCast,
  EngineAskAlike,
  EngineAskList,
  EngineAskColor,
  EngineAskDate,
} EngineQuestion;

typedef enum : uint32_t {
  EngineCastWanted,
  EngineCastSaid,
  EngineCastLeft,
  EngineCastEnded,
  EngineCastStream,
  EngineCastRuns,
  EngineCastFailed,
} EngineCast;

typedef enum : uint32_t {
  EngineDoNotSell,
  EngineDarkPages,
  EngineBlockCookies,
  EngineSpelling,
  EngineLocalPasskeys,
  EngineCareful,
  EngineSecureFirst,
  EngineAhead,
  EngineKeepSession,
  EngineTidyLinks,
  EngineSaver,
  EngineNoAutoplay,
  EngineStill,
  EngineDisguise,
  EngineKeepShot,
  EngineHideFonts,
  EngineStrangers,
  EngineNewest,
  EngineRests,
  EnginePlainLines,
  EnginePicks,
  EngineTips,
  EngineRounds,
  EngineAddonsKnown,
  EngineWays,
} EngineSetting;

typedef enum : uint32_t {
  EnginePasskeyWaiting,
  EnginePasskeyBluetoothOff,
  EnginePasskeyBluetoothDenied,
  EnginePasskeyPhoneFound,
  EnginePasskeyPhoneReady,
  EnginePasskeyDone,
  EnginePasskeyKnown,
  EnginePasskeyFailed,
} EnginePasskeyState;

typedef struct {
  EngineText id;
  EngineText site;
  EngineText user;
  EngineText name;
  EngineText full;
  EngineText key;
  bool checked;
  bool synced;
} EnginePasskey;

typedef enum : uint32_t {
  EngineDownloadRunning,
  EngineDownloadPaused,
  EngineDownloadDone,
  EngineDownloadFailed,
  EngineDownloadCancelled,
} EngineDownloadState;

typedef enum : uint32_t {
  EngineDownloadPause,
  EngineDownloadResume,
  EngineDownloadCancel,
} EngineDownloadAction;

typedef struct {
  EngineRequest id;
  EngineText file;
  EngineText address;
  int64_t received;
  int64_t total;
  EngineDownloadState state;
  bool secret;
} EngineDownload;

typedef struct {
  EngineText address;
  EngineText method;
  EngineText headers;
  EngineText body;
} EngineFetch;

typedef struct {
  EngineText id;
  EngineText site;
  EngineText title;
  EngineText body;
  EngineText icon;
  bool silent;
  bool persistent;
} EngineNotice;

typedef struct {
  EngineText site;
  EngineText name;
  EngineText key;
  EngineText data;
} EngineSign;

typedef struct {
  int32_t x;
  int32_t y;
  EngineText link;
  EngineText image;
  EngineText selection;
  EngineText misspelled;
  EngineText suggestions;
  EngineText title;
  EngineText frame;
  EngineMenuKind kind;
  uint32_t can;
  bool editable;
  EngineText addons;
} EngineMenu;

typedef enum : uint32_t {
  EngineWindowNormal,
  EngineWindowSmall,
  EngineWindowLarge,
  EngineWindowFull,
} EngineWindowState;

typedef struct {
  int32_t id;
  bool popup;
  bool focused;
  EngineWindowState state;
  int32_t x;
  int32_t y;
  int32_t width;
  int32_t height;
  const EngineTab* _Nullable tabs;
  size_t count;
  size_t pinned;
  EngineTab front;
} EngineWindow;

typedef enum : uint32_t {
  EngineWantFront,
  EngineWantMove,
  EngineWantPin,
  EngineWantUnpin,
  EngineWantWindow,
  EngineWantClose,
} EngineWanted;

typedef enum : uint32_t {
  EngineSetsFocus = 1 << 0,
  EngineSetsState = 1 << 1,
  EngineSetsPlace = 1 << 2,
  EngineSetsSize = 1 << 3,
} EngineSets;

typedef struct {
  EngineWanted what;
  EngineText addon;
  EngineTab tab;
  int32_t window;
  int32_t index;
  uint32_t set;
  bool focused;
  EngineWindowState state;
  int32_t x;
  int32_t y;
  int32_t width;
  int32_t height;
} EngineWant;

static const EngineTab EngineAddonGone = UINT64_MAX;

typedef struct {
  uint32_t version;
  EngineText folder;
  EngineText languages;
  EngineText key;
  void (*_Nonnull ready)(void);
  void (*_Nonnull changed)(EngineTab tab, uint32_t changes);
  bool (*_Nonnull opened)(EngineTab from,
                          EngineTab tab,
                          const EngineOpening* _Nonnull how);
  void (*_Nonnull closed)(EngineTab tab);
  void (*_Nonnull ask)(EngineTab tab,
                       EngineRequest request,
                       EngineQuestion question,
                       EngineText site,
                       EngineText detail);
  void (*_Nonnull updated)(EngineRequest request, EngineText detail);
  void (*_Nonnull menu)(EngineTab tab, const EngineMenu* _Nonnull menu);
  void (*_Nonnull serve)(EngineTab tab,
                         EngineRequest request,
                         const EngineFetch* _Nonnull fetch);
  void (*_Nonnull dropped)(EngineRequest request);
  void (*_Nonnull notice)(const EngineNotice* _Nonnull notice);
  void (*_Nonnull unnotice)(EngineText id);
  void (*_Nonnull download)(const EngineDownload* _Nonnull download);
  void (*_Nonnull printed)(EngineTab tab, EngineText title, EngineText pdf);
  void (*_Nonnull passkey)(EngineRequest request, EnginePasskeyState state);
  void (*_Nonnull sign)(EngineTab tab,
                        EngineRequest request,
                        const EngineSign* _Nonnull sign);
  void (*_Nonnull unlock)(EngineTab tab,
                          EngineRequest request,
                          EngineText site,
                          EngineText id);
  void (*_Nonnull visited)(EngineText link,
                           EngineText site,
                           EngineText frame,
                           EngineText page);
  void (*_Nonnull said)(EngineTab tab,
                        EngineRequest script,
                        EngineRequest page,
                        EngineText site,
                        EngineText value);
  void (*_Nonnull floated)(EngineTab tab,
                           void* _Nullable view,
                           int32_t width,
                           int32_t height);
  bool (*_Nonnull swiped)(EngineTab tab, EngineSwipe swipe, double x);
  bool (*_Nonnull want)(const EngineWant* _Nonnull want);
  void (*_Nonnull addon)(EngineText id, EngineTab tab);
  void (*_Nonnull play)(EngineTab tab,
                        EngineRequest request,
                        EngineCast what,
                        EngineText text);
  void (*_Nonnull stage)(EngineTab tools, EngineTab page, EngineTab stage);
  void (*_Nonnull place)(EngineTab page,
                         int32_t x,
                         int32_t y,
                         int32_t width,
                         int32_t height);
  bool apart;
  void (*_Nullable lost)(void);
  void (*_Nullable asked)(EngineTab tools, EngineText text);
} EngineHost;

typedef enum : uint32_t {
  EngineRenewalNone,
  EngineRenewalAsking,
  EngineRenewalFits,
  EngineRenewalUnfit,
  EngineRenewalDone,
} EngineRenewal;

typedef enum : uint32_t {
  EngineMendNone = 0,
  EngineMendAsking = 1 << 0,
  EngineMendUnfit = 1 << 1,
  EngineMendPages = 1 << 2,
  EngineMendRoads = 1 << 3,
  EngineMendPictures = 1 << 4,
} EngineMending;

typedef void (*EngineImageDone)(void* _Nullable context, EngineText png);
typedef void (*EngineTextDone)(void* _Nullable context, EngineText text);

ENGINE_EXPORT void EngineWarm(void);
ENGINE_EXPORT int EngineRun(const EngineHost* _Nonnull host);
ENGINE_EXPORT void EngineQuit(void);
ENGINE_EXPORT EngineRenewal EngineRenew(EngineText folder, bool now);
ENGINE_EXPORT bool EngineRenewed(void);
ENGINE_EXPORT uint32_t EngineMend(EngineText folder, bool quiet);
ENGINE_EXPORT EngineTab EngineOpen(bool secret);
ENGINE_EXPORT EngineTab EngineOpenAlone(void);
ENGINE_EXPORT EngineTab EngineOpenSpace(EngineText name);
ENGINE_EXPORT EngineTab EngineReopen(EngineText space, EngineText saved);
ENGINE_EXPORT size_t EngineTabs(char* _Nullable out, size_t room);
ENGINE_EXPORT void EngineClose(EngineTab tab);
ENGINE_EXPORT void* _Nullable EngineView(EngineTab tab);
ENGINE_EXPORT bool EngineLoad(EngineTab tab, EngineText address);
ENGINE_EXPORT bool EngineLoadPlain(EngineTab tab, EngineText address);
ENGINE_EXPORT size_t EngineTidy(EngineText address,
                                char* _Nullable out,
                                size_t room);
ENGINE_EXPORT void EngineExpect(EngineTab tab,
                                EngineText address,
                                int32_t times);
ENGINE_EXPORT void EngineDo(EngineTab tab, EngineAction action);
ENGINE_EXPORT void EngineGo(EngineTab tab, int32_t steps);
ENGINE_EXPORT bool EngineRestore(EngineTab tab, EngineText history);
ENGINE_EXPORT void EngineZoom(EngineTab tab, double percent);
ENGINE_EXPORT void EngineGlass(EngineTab tab, double clear);
ENGINE_EXPORT uint32_t EngineGet(EngineTab tab);
ENGINE_EXPORT size_t EngineRead(EngineTab tab,
                                EngineChange what,
                                char* _Nullable out,
                                size_t room);
ENGINE_EXPORT void EngineAnswer(EngineRequest request,
                                bool yes,
                                EngineText text);
ENGINE_EXPORT void EngineTry(EngineRequest request, EngineText text);
ENGINE_EXPORT void EngineReply(EngineRequest request,
                               EngineText key,
                               EngineText data);
ENGINE_EXPORT void EngineFind(EngineTab tab,
                              EngineText text,
                              bool forward,
                              bool again);
ENGINE_EXPORT void EngineFindStop(EngineTab tab);
ENGINE_EXPORT EngineTab EngineInspect(EngineTab tab, int32_t x, int32_t y);
ENGINE_EXPORT void EngineToolsColor(EngineTab tools, uint32_t color);
ENGINE_EXPORT void EngineToolsCorner(EngineTab tools, int32_t radius);
ENGINE_EXPORT void EngineToolsTell(EngineTab tools, EngineText text);
ENGINE_EXPORT void EngineToolsUnstage(EngineTab tools);
ENGINE_EXPORT void EngineLock(EngineTab tab, bool on);
ENGINE_EXPORT void EnginePrint(EngineTab tab);
ENGINE_EXPORT void EnginePaper(double width, double height, double margin);
ENGINE_EXPORT void EngineSave(EngineTab tab, EngineText address);
ENGINE_EXPORT void EngineReplace(EngineTab tab, EngineText word);
ENGINE_EXPORT void EngineDownloadDo(EngineRequest download,
                                    EngineDownloadAction action);
ENGINE_EXPORT void EngineAllowCookies(EngineText site, bool allow);
ENGINE_EXPORT void EngineCarefulWith(EngineText site, bool on);
ENGINE_EXPORT void EngineAllowPopups(EngineText site, bool allow);
ENGINE_EXPORT void EngineCookies(
    EngineText address,
    void* _Nullable context,
    void (*_Nonnull done)(void* _Nullable context, EngineText cookies));
typedef void (*EngineKeyDone)(void* _Nullable context,
                              EngineText credential,
                              EngineText key,
                              EngineText next);
ENGINE_EXPORT void EngineKey(EngineText site,
                             EngineText credential,
                             EngineText salt,
                             EngineText next,
                             void* _Nullable context,
                             EngineKeyDone _Nonnull done);
ENGINE_EXPORT void EnginePasskeys(
    void* _Nullable context,
    void (*_Nonnull done)(void* _Nullable context, EngineText passkeys));
ENGINE_EXPORT void EngineForgetPasskey(EngineText id);
ENGINE_EXPORT void EngineGivePasskey(
    const EnginePasskey* _Nonnull passkey,
    void* _Nullable context,
    void (*_Nonnull done)(void* _Nullable context, EngineText problem));
ENGINE_EXPORT void EngineVisited(EngineText link,
                                 EngineText site,
                                 EngineText frame);
ENGINE_EXPORT void EngineForgetVisits(void);
ENGINE_EXPORT void EngineAskAgain(EngineText host);
ENGINE_EXPORT void EngineSweep(EngineText kept);
ENGINE_EXPORT void EngineClear(EngineText site,
                               bool data,
                               bool cache,
                               double seconds);
ENGINE_EXPORT void EngineNoticed(EngineText id,
                                 EngineText site,
                                 bool persistent,
                                 bool clicked);
ENGINE_EXPORT EngineRequest EngineAddScript(EngineText code,
                                            bool frames,
                                            bool secret);
ENGINE_EXPORT void EngineRemoveScript(EngineRequest script);
ENGINE_EXPORT void EngineRunScripts(void);
ENGINE_EXPORT void EngineScreens(bool any);
ENGINE_EXPORT bool EngineCastTo(EngineTab tab);
ENGINE_EXPORT void EngineCastSay(EngineRequest request, EngineText text);
ENGINE_EXPORT void EngineCastEnd(EngineRequest request, bool over);
ENGINE_EXPORT EngineRequest EngineMirror(EngineTab tab,
                                         EngineText address,
                                         EngineText name,
                                         EngineText to);
ENGINE_EXPORT void EngineMirrorSay(EngineRequest request,
                                   EngineText space,
                                   EngineText text);
ENGINE_EXPORT void EngineMirrorEnd(EngineRequest request);
ENGINE_EXPORT void EngineMenuDo(EngineTab tab, EngineMenuAction action);
ENGINE_EXPORT void EngineSeek(EngineTab tab, double seconds);
ENGINE_EXPORT void EngineVolume(EngineTab tab, double volume);
typedef void (*EngineShotDone)(void* _Nullable context, void* _Nullable image);
ENGINE_EXPORT void EngineShot(EngineTab tab,
                              void* _Nullable context,
                              EngineShotDone _Nonnull done);
ENGINE_EXPORT void EnginePicture(EngineTab tab,
                                 int32_t width,
                                 void* _Nullable context,
                                 EngineImageDone _Nonnull done);
typedef void (*EngineSnapDone)(void* _Nullable context,
                               void* _Nullable image,
                               EngineText about);
ENGINE_EXPORT void EngineSnap(EngineTab tab,
                              int32_t width,
                              double changed,
                              void* _Nullable context,
                              EngineSnapDone _Nonnull done);
ENGINE_EXPORT void EngineAbout(EngineTab tab,
                               void* _Nullable context,
                               EngineTextDone _Nonnull done);
ENGINE_EXPORT void EngineUnsaved(EngineTab tab,
                                 void* _Nullable context,
                                 EngineTextDone _Nonnull done);
ENGINE_EXPORT void EngineSeen(EngineTab tab,
                              void* _Nullable context,
                              EngineTextDone _Nonnull done);
ENGINE_EXPORT void EngineRested(EngineTab tab,
                                void* _Nullable context,
                                EngineTextDone _Nonnull done);
ENGINE_EXPORT void EngineForgetRest(EngineTab tab);
ENGINE_EXPORT void EngineImage(EngineTab tab,
                               EngineText address,
                               int32_t size,
                               void* _Nullable context,
                               EngineImageDone _Nonnull done);
ENGINE_EXPORT bool EngineJoin(EngineTab tab, bool on);
ENGINE_EXPORT void EngineLook(EngineTab tab,
                              void* _Nullable context,
                              EngineTextDone _Nonnull done);
ENGINE_EXPORT void EngineAct(EngineTab tab,
                             EngineText what,
                             void* _Nullable context,
                             EngineTextDone _Nonnull done);
ENGINE_EXPORT void EnginePack(EngineTab tab,
                              void* _Nullable context,
                              EngineTextDone _Nonnull done);
ENGINE_EXPORT void EngineUnpack(EngineTab tab,
                                EngineText parcel,
                                void* _Nullable context,
                                EngineTextDone _Nonnull done);
ENGINE_EXPORT void EngineLinkTo(EngineTab tab,
                                void* _Nullable context,
                                EngineTextDone _Nonnull done);
ENGINE_EXPORT bool EngineSavePage(EngineTab tab, EngineText file);
ENGINE_EXPORT void EngineHear(EngineRequest request,
                              EngineText text,
                              bool final);
ENGINE_EXPORT void EnginePush(EngineText site,
                              int64_t registration,
                              EngineText payload);
ENGINE_EXPORT void EngineSay(EngineRequest page, EngineText code);
ENGINE_EXPORT void EngineSet(EngineSetting setting, bool on);
typedef void (*EngineAddonDone)(void* _Nullable context,
                                EngineText id,
                                EngineText problem);
ENGINE_EXPORT void EngineAddAddon(EngineText folder,
                                  void* _Nullable context,
                                  EngineAddonDone _Nonnull done);
ENGINE_EXPORT bool EngineDropAddon(EngineText id);
ENGINE_EXPORT bool EngineRestAddon(EngineText id);
ENGINE_EXPORT bool EngineAddonWaits(EngineText id, bool on);
ENGINE_EXPORT bool EngineAddonNeeds(EngineText id, EngineText words);
ENGINE_EXPORT bool EngineAddonOff(EngineText id, EngineText sites);
ENGINE_EXPORT bool EngineAddonReach(EngineText id, EngineText hosts);
ENGINE_EXPORT size_t EngineAddons(char* _Nullable out, size_t room);
ENGINE_EXPORT size_t EngineReadAddon(EngineText id,
                                     EngineTab tab,
                                     char* _Nullable out,
                                     size_t room);
ENGINE_EXPORT void EngineAddonIcon(EngineText id,
                                   EngineTab tab,
                                   int32_t size,
                                   void* _Nullable context,
                                   EngineImageDone _Nonnull done);
ENGINE_EXPORT bool EnginePressAddon(EngineText id, EngineTab tab);
ENGINE_EXPORT EngineTab EngineOpenAddonOptions(EngineText id);
ENGINE_EXPORT size_t EngineReadAddonMenu(EngineText id,
                                         char* _Nullable out,
                                         size_t room);
ENGINE_EXPORT bool EngineAddonMenuDo(EngineTab tab,
                                     EngineText id,
                                     EngineText item);
ENGINE_EXPORT bool EngineAddonKey(EngineText id,
                                  EngineText name,
                                  EngineText shown);
ENGINE_EXPORT bool EngineAddonKeyDo(EngineTab tab,
                                    EngineText id,
                                    EngineText name);
ENGINE_EXPORT void EngineArrange(const EngineWindow* _Nonnull window);
ENGINE_EXPORT void EngineDropWindow(int32_t id);
ENGINE_EXPORT bool EngineOwn(EngineText site, bool on);
ENGINE_EXPORT bool EngineDanger(EngineText marks);
ENGINE_EXPORT bool EngineStyle(EngineText site, EngineText style);
ENGINE_EXPORT bool EngineFree(EngineText sites);
ENGINE_EXPORT bool EngineFonts(EngineText sites);
ENGINE_EXPORT bool EnginePick(EngineTab tab, bool on);
ENGINE_EXPORT bool EngineAway(EngineText sites);
ENGINE_EXPORT void EngineReserve(EngineText keys);
ENGINE_EXPORT void EngineKnown(EngineText sites);
ENGINE_EXPORT bool EngineIsSite(EngineText host);
ENGINE_EXPORT size_t EngineSite(EngineText address,
                                char* _Nullable out,
                                size_t room);
ENGINE_EXPORT void EngineTold(EngineText site, EngineText yes, EngineText no);
ENGINE_EXPORT bool EngineKin(EngineText ranges);
ENGINE_EXPORT bool EngineRoute(EngineText server,
                               EngineText user,
                               EngineText password);
ENGINE_EXPORT bool EnginePrivately(EngineText resolver, bool routed);
ENGINE_EXPORT bool EngineRouteSite(EngineText site, int32_t seconds);
ENGINE_EXPORT bool EngineAskOthers(EngineText servers);
ENGINE_EXPORT bool EngineResolver(EngineText address);
ENGINE_EXPORT void EngineRevoked(EngineText list);
ENGINE_EXPORT bool EngineServe(EngineText site, bool on);
ENGINE_EXPORT bool EngineServeStart(EngineRequest request,
                                    int32_t status,
                                    EngineText headers);
ENGINE_EXPORT size_t EngineServeBytes(EngineRequest request, EngineText bytes);
ENGINE_EXPORT void EngineServeEnd(EngineRequest request, bool ok);

#ifdef __cplusplus
}
#endif

#endif
