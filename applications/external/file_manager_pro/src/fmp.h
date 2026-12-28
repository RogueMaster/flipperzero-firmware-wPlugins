/* File Manager Pro - shared application definitions.
 * Target: Momentum firmware (Flipper Zero, f7).
 */
#pragma once

#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <gui/view.h>
#include <gui/view_dispatcher.h>
#include <gui/modules/text_input.h>
#include <input/input.h>
#include <notification/notification.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>
#include <toolbox/version.h>

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FMP_APP_NAME      "File Manager Pro"
#define FMP_APP_VERSION   "1.1"
#define FMP_ABOUT_PAGES   4 /* About screen: app, features, how to receive (2 pages) */
#define FMP_APP_ID        "file_manager_pro"
#define FMP_BASE_DIR      "/ext/.file_manager_pro"
#define FMP_RECYCLE_DIR   FMP_BASE_DIR "/recycle"
#define FMP_SETTINGS_FILE FMP_BASE_DIR "/settings.cfg"
#define FMP_FAV_FILE      FMP_BASE_DIR "/favorites.txt"
#define FMP_QUICK_FILE    FMP_BASE_DIR "/quick.txt"
#define FMP_RECENT_FILE   FMP_BASE_DIR "/recent.txt"
#define FMP_HISTORY_FILE  FMP_BASE_DIR "/history.txt"

#define FMP_PATH_MAX        256
#define FMP_FIND_MAX        39 /* longest text "Find" query */
#define FMP_SEGMENT_MAX     200 /* longest single path component the app accepts */
#define FMP_INPUT_MAX       512
#define FMP_ROW_H           9
/* Every list and menu uses the whole body: 6 rows at y = 10, 19, ..., 55.
 * No screen has a footer bar; the last highlight bar ends on row 62 and row 63
 * stays empty everywhere. */
#define FMP_ROWS            6
#define FMP_MENU_ROWS       FMP_ROWS
#define FMP_SCAN_DEPTH      10
#define FMP_JOB_DEPTH       24 /* max folder levels one job / size measurement walks */
#define FMP_COPY_CHUNK      4096
#define FMP_TEXT_PREVIEW    (256UL * 1024UL)
#define FMP_EDIT_MAX        8192
#define FMP_EDIT_LINES      256
#define FMP_CACHE_ITEMS_MAX 1024 /* directory cache stops here (~16 KB of items) */
#define FMP_CACHE_NAMES_MAX (16 * 1024) /* and here for the name pool */
#define FMP_SELECT_MAX      64
#define FMP_SEARCH_MAX      32
#define FMP_JOB_ROOTS_MAX   64
#define FMP_QUICK_MAX       14
#define FMP_QUICK_CUSTOM    6
#define FMP_FAV_MAX         10
#define FMP_RECENT_MAX      8
#define FMP_HISTORY_MAX     16
#define FMP_BIN_MAX         32
#define FMP_DUP_FILES       64
#define FMP_DUP_GROUPS      8
#define FMP_DUP_MEMBERS     6
#define FMP_STORAGE_LARGEST 12
#define FMP_STORAGE_FOLDERS 8
#define FMP_STORAGE_EXTS    16
/* Extension grouping key: the whole extension up to 23 characters, so distinct
 * long extensions (.jpeg2000 / .jpeg2001) never share a bucket. The list view
 * still shows only the first 8 characters. */
#define FMP_EXT_KEY_MAX     24

#define FMP_VIEW_MAIN       1
#define FMP_VIEW_TEXT_INPUT 2

#define FMP_EVT_INPUT_DONE 1
#define FMP_EVT_TICK       2
#define FMP_EVT_STOP       3

/* ------------------------------------------------------------------------- */
/* Persistent and navigation enums                                           */
/* ------------------------------------------------------------------------- */

typedef enum {
    FmpSortName = 0,
    FmpSortSize,
    FmpSortType,
    FmpSortModified,
    FmpSortKeyCount,
} FmpSortKey;

typedef enum {
    FmpScreenMenu = 0,
    FmpScreenBrowse,
    FmpScreenActionMenu,
    FmpScreenConfirm,
    FmpScreenMessage,
    FmpScreenQuick,
    FmpScreenSearch,
    FmpScreenResults,
    FmpScreenStorage,
    FmpScreenStorageFolders,
    FmpScreenStorageExts,
    FmpScreenLargest,
    FmpScreenDupStats,
    FmpScreenDupGroup,
    FmpScreenRecycle,
    FmpScreenInfo,
    FmpScreenText,
    FmpScreenEditor,
    FmpScreenHex,
    FmpScreenFavorites,
    FmpScreenRecent,
    FmpScreenHistory,
    FmpScreenSettings,
    FmpScreenAbout,
    FmpScreenProgress,
    FmpScreenConflict,
    FmpScreenSend,
} FmpScreen;

typedef enum {
    FmpTypeFolder = 0,
    FmpTypeNfc,
    FmpTypeIr,
    FmpTypeSubghz,
    FmpTypeApp,
    FmpTypeText,
    FmpTypeConfig,
    FmpTypeImage,
    FmpTypeUnknown,
    FmpTypeCount,
} FmpFileType;

/* Global action IDs used by menus and button handlers. */
typedef enum {
    FmpActNone = 0,
    FmpActOpen,
    FmpActCopy,
    FmpActCut,
    FmpActPaste,
    FmpActPasteRoot,
    FmpActClipClear,
    FmpActRename,
    FmpActDelete,
    FmpActNewFolder,
    FmpActNewFile,
    FmpActInfo,
    FmpActAddFav,
    FmpActAddQuick,
    FmpActSelectMode,
    FmpActSortByName,
    FmpActSortBySize,
    FmpActSortByType,
    FmpActSortByModified,
    FmpActSortToggleOrder,
    FmpActFilterClear,
    FmpActFilterNfc,
    FmpActFilterIr,
    FmpActFilterSubghz,
    FmpActFilterText,
    FmpActFilterApps,
    FmpActFilterMenu,
    FmpActRefresh,
    FmpActPageMenu,
    FmpActBatchMenu,
    FmpActSelectAll,
    FmpActDeselectAll,
    FmpActInvert,
    FmpActSelectExt,
    FmpActSelectExtNfc,
    FmpActSelectExtIr,
    FmpActSelectExtSubghz,
    FmpActSelectExtApps,
    FmpActSelectExtText,
    FmpActSelectExtConfig,
    FmpActSelectExtImage,
    FmpActSelectExtCustom,
    FmpActSelectExit,
    FmpActConfirmYes,
    FmpActConfirmNo,
    FmpActConflictKeep,
    FmpActConflictSkip,
    FmpActConflictReplace,
    FmpActConflictCancel,
    FmpActConflictApplyAll,
    FmpActConflictToggle,
    FmpActSearchRun,
    FmpActSearchEditQuery,
    FmpActSearchType,
    FmpActSearchScope,
    FmpActSearchSize,
    FmpActSearchDate,
    FmpActSearchRecursive,
    FmpActSearchReset,
    FmpActSearchCancel,
    FmpActSearchEditFilters,
    FmpActSearchAgain,
    FmpActOpenFolder,
    FmpActResultSelect,
    FmpActStorageDetails,
    FmpActStorageLargest,
    FmpActStorageFolders,
    FmpActStorageExts,
    FmpActStorageRescan,
    FmpActStorageCancel,
    FmpActDupScan,
    FmpActDupView,
    FmpActDupNextGroup,
    FmpActDupPrevGroup,
    FmpActDupTrash,
    FmpActDupDelete,
    FmpActDupResetSelection,
    FmpActRestore,
    FmpActRestoreKeep,
    FmpActRestoreReplace,
    FmpActRestoreAll,
    FmpActEmptyBin,
    FmpActDeleteForever,
    FmpActTextPrev,
    FmpActTextNext,
    FmpActTextFind,
    FmpActTextFindNext,
    FmpActTextGoto,
    FmpActTextLines,
    FmpActTextEdit,
    FmpActTextHex,
    FmpActHexToggle,
    FmpActHexJump,
    FmpActEditLine,
    FmpActEditAddAfter,
    FmpActEditInsertBefore,
    FmpActEditDeleteLine,
    FmpActEditSave,
    FmpActEditExit,
    FmpActEditDiscard,
    FmpActEditBackup,
    FmpActFavRemove,
    FmpActRecentRemove,
    FmpActRecentClear,
    FmpActHistoryClear,
    FmpActHistoryDetails,
    FmpActQuickAdd,
    FmpActQuickRemove,
    FmpActAboutNext,
    FmpActAboutPrev,
    FmpActReceivePhone,
} FmpAction;

typedef enum {
    FmpMenuNone = 0,
    FmpMenuBrowseItem,
    FmpMenuBrowsePage,
    FmpMenuBatch,
    FmpMenuSelectExt,
    FmpMenuBrowseFilter,
    FmpMenuClipboard,
    FmpMenuResultsItem,
    FmpMenuResultsPage,
    FmpMenuStorageDetails,
    FmpMenuLargestItem,
    FmpMenuDupStats,
    FmpMenuDupGroup,
    FmpMenuRecycleItem,
    FmpMenuRecyclePage,
    FmpMenuFavItem,
    FmpMenuFavPage,
    FmpMenuRecentItem,
    FmpMenuRecentPage,
    FmpMenuQuickItem,
    FmpMenuQuickPage,
    FmpMenuHistoryPage,
    FmpMenuText,
    FmpMenuEditor,
    FmpMenuHex,
    FmpMenuInfo,
    FmpMenuAbout,
} FmpMenuKind;

typedef enum {
    FmpConfirmNone = 0,
    FmpConfirmConflictReplace,
    FmpConfirmBatchDelete,
    FmpConfirmBinDelete,
    FmpConfirmBinEmpty,
    FmpConfirmRestoreReplace,
    FmpConfirmEditSave,
    FmpConfirmEditDiscard,
    FmpConfirmEditOverwrite,
    FmpConfirmHistoryClear,
    FmpConfirmRecentClear,
    FmpConfirmRenameOverwrite,
    FmpConfirmDupDelete,
} FmpConfirmId;

typedef enum {
    FmpInputNone = 0,
    FmpInputSearchQuery,
    FmpInputNewFolder,
    FmpInputNewFile,
    FmpInputRename,
    FmpInputSelectExt,
    FmpInputHexJump,
    FmpInputTextFind,
    FmpInputTextGoto,
    FmpInputEditLine,
    FmpInputFavLabel,
    FmpInputQuickPath,
    FmpInputQuickLabel,
} FmpInputAction;

typedef enum {
    FmpClipNone = 0,
    FmpClipCopy,
    FmpClipCut,
} FmpClipMode;

typedef enum {
    FmpJobNone = 0,
    FmpJobCopy,
    FmpJobMove,
    FmpJobTrash,
    FmpJobDelete,
} FmpJobKind;

typedef enum {
    FmpJobIdle = 0,
    FmpJobRunning,
    FmpJobConflict,
    FmpJobDone,
    FmpJobCancelled,
    FmpJobError,
} FmpJobState;

/* ------------------------------------------------------------------------- */
/* Containers                                                                */
/* ------------------------------------------------------------------------- */

typedef struct {
    char (*items)[FMP_PATH_MAX];
    uint16_t count;
    uint16_t cap;
    uint16_t limit;
} FmpPathList;

typedef struct {
    uint8_t hidden;
    uint8_t sort_key;
    uint8_t sort_desc;
    uint8_t recycle;
    uint8_t confirm_del;
    uint8_t history;
    uint8_t recent;
    uint8_t backup;
    uint8_t vibro;
} FmpSettings;

typedef struct {
    uint32_t name_off;
    uint16_t name_len;
    uint8_t type;
    uint8_t flags; /* bit0: directory */
    uint64_t size;
    uint32_t mtime;
} FmpDirItem;

typedef struct {
    FmpDirItem* items;
    char* names;
    uint16_t count;
    uint16_t cap;
    uint32_t names_len;
    uint32_t names_cap;
    uint64_t total_size;
    uint8_t truncated;
    uint8_t listed;
} FmpDirCache;

typedef struct {
    char path[FMP_PATH_MAX];
    char home[FMP_PATH_MAX];
    char filter_ext[48];
    char filter_label[20];
    uint8_t origin;
    uint8_t depth;
    uint16_t saved_cursor[12];
    uint16_t saved_top[12];
    uint16_t cursor;
    uint16_t top;
    FmpDirCache cache;
    uint8_t opened;
} FmpBrowseState;

typedef struct {
    char label[22];
    char path[FMP_PATH_MAX];
    char filter[40];
    char filter_label[20];
    uint8_t mode; /* 0 browse, 1 search by type */
    uint8_t icon;
    uint8_t builtin;
    uint8_t search_type;
} FmpQuickItem;

typedef struct {
    char label[22];
    char path[FMP_PATH_MAX];
    uint8_t is_dir;
} FmpFavItem;

typedef struct {
    char path[FMP_PATH_MAX];
    uint32_t when;
} FmpRecentItem;

typedef struct {
    uint32_t when;
    uint16_t count;
    uint8_t type;
    uint8_t ok;
} FmpHistoryItem;

/* ------------------------------------------------------------------------- */
/* Search                                                                    */
/* ------------------------------------------------------------------------- */

typedef struct {
    File* file;
    char path[FMP_PATH_MAX];
} FmpScanFrame;

typedef struct {
    FmpScanFrame frames[FMP_SCAN_DEPTH];
    uint8_t depth;
} FmpScanFrames;

typedef struct {
    char query[40];
    uint8_t type; /* 0 all, 1..8 = FmpFileType+? (FmpTypeNfc..), 9 folders */
    uint8_t scope; /* 0 /ext, 1 /int */
    uint8_t size; /* 0 any, 1 <10KB, 2 >1MB, 3 >10MB */
    uint8_t date; /* 0 any, 1 last 7d, 2 last 30d, 3 older than 1y */
    uint8_t recursive;
    uint8_t form_index;
    uint8_t active;
    uint8_t done;
    uint8_t cancelled;
    uint8_t error;
    uint8_t truncated;
    uint32_t seen;
    uint32_t matched;
    uint32_t tick_entries;
    uint32_t started_at;
    uint16_t cursor;
    uint16_t top;
    FmpPathList results;
    FmpScanFrames* frames;
} FmpSearchState;

/* ------------------------------------------------------------------------- */
/* Storage analyzer                                                          */
/* ------------------------------------------------------------------------- */

typedef struct {
    char path[FMP_PATH_MAX];
    uint64_t size;
} FmpLargeFile;

typedef struct {
    char name[40];
    uint64_t size;
} FmpNamedSize;

typedef struct {
    char ext[FMP_EXT_KEY_MAX];
    uint32_t count;
    uint64_t bytes;
} FmpExtStat;

typedef struct {
    uint8_t phase; /* 0 idle, 1 scanning, 2 done, 3 cancelled, 4 error */
    uint8_t error;
    uint64_t total;
    uint64_t free_space;
    uint64_t used;
    uint64_t scan_bytes;
    uint32_t scan_files;
    uint32_t scan_dirs;
    uint32_t scan_entries;
    uint64_t cat[5]; /* apps, nfc, ir, subghz, other */
    FmpLargeFile* largest; /* FMP_STORAGE_LARGEST entries, allocated by a scan */
    uint8_t largest_count;
    FmpNamedSize folders[FMP_STORAGE_FOLDERS];
    uint8_t folder_count;
    FmpExtStat exts[FMP_STORAGE_EXTS];
    uint8_t ext_count;
    uint32_t ext_overflow;
    FmpScanFrames* frames;
    uint16_t cursor;
    uint16_t top;
} FmpStorageState;

/* ------------------------------------------------------------------------- */
/* Duplicate finder                                                          */
/* ------------------------------------------------------------------------- */

typedef struct {
    char path[FMP_PATH_MAX];
    uint64_t size;
    uint64_t hash;
    uint8_t grouped;
} FmpDupFile;

typedef struct {
    uint64_t size;
    uint16_t selected_mask;
    uint8_t count;
    uint8_t verified; /* 0 pending, 1 verified, 2 failed */
    uint8_t members[FMP_DUP_MEMBERS];
} FmpDupGroup;

typedef struct {
    uint8_t phase; /* 0 idle, 1 scanning, 2 verifying, 3 done, 4 cancelled, 5 error */
    uint8_t error;
    uint8_t truncated;
    uint8_t scan_has_file;
    uint8_t current_group;
    uint8_t cursor;
    uint8_t top;
    FmpDupFile* files;
    uint16_t file_count;
    uint16_t file_cap;
    FmpDupGroup* groups;
    uint8_t group_count;
    uint8_t group_cap;
    uint32_t files_seen;
    uint32_t files_scanned;
    uint32_t tick_entries;
    uint64_t potential;
    FmpScanFrames* frames;
    File* file;
    char scan_path[FMP_PATH_MAX];
    uint64_t scan_size;
    uint64_t scan_pos;
    uint64_t scan_hash;
    uint8_t verify_group;
    uint8_t verify_member;
    File* va;
    File* vb;
    uint64_t verify_pos;
} FmpDupState;

/* ------------------------------------------------------------------------- */
/* Recycle bin                                                               */
/* ------------------------------------------------------------------------- */

typedef struct {
    char entry[48];
    char original[FMP_PATH_MAX];
    uint64_t size;
    uint32_t when;
    uint8_t is_dir;
} FmpBinItem;

typedef struct {
    FmpBinItem* items;
    uint16_t count;
    uint16_t cursor;
    uint16_t top; /* first visible row */
    uint16_t hidden; /* valid entries older than the listed FMP_BIN_MAX ones */
    uint64_t total; /* size of the listed entries */
    uint8_t loaded;
} FmpRecycleState;

/* ------------------------------------------------------------------------- */
/* Info, text, editor, hex                                                   */
/* ------------------------------------------------------------------------- */

typedef struct {
    char path[FMP_PATH_MAX];
    char dir[FMP_PATH_MAX];
    char name[64];
    uint64_t size;
    uint32_t mtime;
    uint8_t is_dir;
    uint8_t type;
    uint8_t writable;
    uint8_t loaded;
} FmpInfoState;

typedef struct {
    char path[FMP_PATH_MAX];
    uint32_t size;
    uint32_t preview_size;
    uint32_t pages;
    uint16_t page;
    uint8_t line_numbers;
    uint8_t row_count;
    char rows[FMP_ROWS][22];
    uint32_t row_line[FMP_ROWS];
    char find_query[FMP_FIND_MAX + 1];
    uint32_t find_from;
    uint8_t has_find;
    uint16_t find_hit_page;
} FmpTextState;

typedef struct {
    char path[FMP_PATH_MAX];
    char* buf;
    uint16_t buf_len;
    uint16_t buf_cap;
    uint16_t* line_off; /* FMP_EDIT_LINES + 1 entries, allocated while open */
    uint16_t* line_len;
    uint16_t line_count;
    uint16_t cursor;
    uint16_t top;
    uint8_t dirty;
    uint8_t backup;
    uint8_t saving;
} FmpEditorState;

typedef struct {
    char path[FMP_PATH_MAX];
    uint32_t size;
    uint32_t pages;
    uint32_t page;
    uint8_t ascii;
    uint8_t selected;
    uint8_t data[16];
    uint8_t data_len;
} FmpHexState;

/* ------------------------------------------------------------------------- */
/* Jobs                                                                      */
/* ------------------------------------------------------------------------- */

typedef struct {
    File* dir;
    char src_dir[FMP_PATH_MAX];
    char dst_dir[FMP_PATH_MAX];
    char backup[FMP_PATH_MAX];
    uint8_t has_backup;
} FmpJobFrame;

typedef struct {
    uint8_t kind;
    uint8_t state;
    uint8_t return_screen;
    uint8_t return_reload;
    FmpPathList roots;
    char (*root_dst)[FMP_PATH_MAX];
    uint8_t root_count;
    uint8_t root_idx;
    uint16_t next_id;
    FmpJobFrame* frames; /* grown on demand up to FMP_JOB_DEPTH entries */
    uint8_t frames_cap;
    uint8_t depth;
    /* pending conflict */
    uint8_t pending; /* 0 none, 1 file, 2 dir */
    uint8_t pending_is_root;
    uint8_t pending_can_keep;
    uint8_t pending_dst_dir; /* 1 when the existing destination is a folder */
    uint8_t pending_replace_ok; /* 0 when Replace would destroy a mismatched item or itself */
    char pending_src[FMP_PATH_MAX];
    char pending_dst[FMP_PATH_MAX];
    uint8_t apply_choice; /* 0 none, 1 keep both, 2 skip, 3 replace */
    uint8_t conflict_has_choice; /* pending conflict reply: 0 unresolved, 1..3 */
    uint8_t from_clipboard;
    uint8_t phase; /* 1 copy pass, 2 delete pass */
    FmpPathList skipped_src; /* sources the user chose to skip (kept on move/trash) */
    /* active file copy / verify */
    uint8_t cur_active;
    uint8_t cur_phase; /* 1 copy, 2 read-back verify */
    uint8_t cur_replace;
    uint8_t cur_is_root;
    uint8_t cur_has_backup;
    File* src_file;
    File* dst_file;
    char cur_src[FMP_PATH_MAX];
    char cur_dst[FMP_PATH_MAX];
    char cur_tmp[FMP_PATH_MAX];
    char cur_backup[FMP_PATH_MAX];
    uint64_t cur_size;
    uint64_t cur_done;
    uint64_t cur_readback;
    uint64_t src_hash;
    uint64_t dst_hash;
    /* progress */
    uint64_t total_bytes;
    uint64_t done_bytes;
    uint32_t total_files;
    uint32_t done_files;
    uint32_t skipped;
    uint32_t tick_entries;
    char message[48];
    uint8_t history_recorded;
    uint8_t cancel_requested;
} FmpJob;

/* ------------------------------------------------------------------------- */
/* Messages, confirmation state and the application                          */
/* ------------------------------------------------------------------------- */

typedef struct {
    uint8_t id;
    uint8_t selected;
    FmpScreen return_screen;
    char title[24];
    char lines[4][25];
    char ok_label[14];
    char cancel_label[14];
    uint16_t arg;
} FmpConfirmState;

typedef struct {
    FmpScreen return_screen;
    char title[24];
    char lines[5][25];
} FmpMessageState;

/* ------------------------------------------------------------------------- */
/* Receive from Phone: "FM" wire protocol over a BLE serial profile          */
/* ------------------------------------------------------------------------- */

/* Frame: 'F' 'M' | type u8 | len u16 LE | payload[len] | crc16 u16 LE.
 * The phone sends INFO / DATA / END / CANCEL; the Flipper only answers with
 * short control frames (ACCEPT / ACK / DONE / CANCEL). */
#define FMP_SHARE_TX_MAX            32 /* Flipper -> phone control frame, CRC included  */
#define FMP_SHARE_CHUNK             128 /* file bytes per DATA frame from the phone      */
#define FMP_SHARE_PHONE_PAYLOAD_MAX (8 + FMP_SHARE_CHUNK) /* largest payload from the phone */
#define FMP_SHARE_PHONE_FRAME_MAX   (7 + FMP_SHARE_PHONE_PAYLOAD_MAX)
#define FMP_SHARE_RX_RING           256 /* bytes buffered between callback and tick      */
#define FMP_SHARE_NAME_MAX          120 /* longest file name accepted from the phone     */

#define FMP_SHARE_TYPE_ACCEPT 0x04
#define FMP_SHARE_TYPE_ACK    0x05
#define FMP_SHARE_TYPE_INFO   0x10
#define FMP_SHARE_TYPE_DATA   0x11
#define FMP_SHARE_TYPE_END    0x12
#define FMP_SHARE_TYPE_DONE   0x20
#define FMP_SHARE_TYPE_CANCEL 0x21

/* ACCEPT reply status (why the offered file cannot be taken) */
#define FMP_SHARE_ACCEPT_OK        0
#define FMP_SHARE_ACCEPT_BAD_NAME  1
#define FMP_SHARE_ACCEPT_NO_SPACE  2
#define FMP_SHARE_ACCEPT_NO_CREATE 3
#define FMP_SHARE_ACCEPT_NO_MEM    4

/* DONE reply status (verdict on the finished file) */
#define FMP_SHARE_DONE_OK     0
#define FMP_SHARE_DONE_VERIFY 1

#define FMP_SHARE_HASH_BASIS 14695981039346656037ULL

typedef enum {
    FmpShareIdle = 0, /* nothing started                                       */
    FmpShareWaitInfo, /* waiting for the phone to offer a file (INFO)          */
    FmpShareData, /* receiving DATA chunks, then END                       */
    FmpShareReply, /* flushing DONE or CANCEL, then entering reply_next     */
    FmpShareDone, /* every offered file was saved and verified             */
    FmpShareCancelled, /* stopped by Back on the Flipper or by the phone        */
    FmpShareError, /* failed; see error[]                                   */
} FmpSharePhase;

/* Receive-only state that varies with paths and names: one heap block of
 * 633 bytes, allocated while the phone screen is open. */
typedef struct {
    char dir[FMP_PATH_MAX]; /* folder that receives the files                */
    char path[FMP_PATH_MAX]; /* destination of the file in progress           */
    char name[FMP_SHARE_NAME_MAX + 1]; /* name announced by the phone / saved */
} FmpShareRx;

typedef struct {
    /* Active transfer */
    uint8_t phase;
    uint8_t reply_next; /* phase entered once the pending reply was sent */
    uint8_t file_index; /* index announced by the phone */
    uint8_t file_count; /* count announced by the phone */
    uint8_t saved_count; /* files that arrived verified */
    char error[24];

    /* Current file */
    File* file;
    uint64_t file_size; /* size announced in INFO */
    uint64_t received; /* bytes written so far (also the last ACKed offset) */
    uint64_t hash; /* FNV-1a 64 over the bytes written so far */

    /* Outgoing reply frame (retried until the transport accepts it) */
    uint8_t frame_ready;
    volatile uint8_t tx_busy; /* set by transport when a frame is in flight */
    uint16_t tx_len;
    uint8_t* tx_frame; /* FMP_SHARE_TX_MAX bytes, allocated while receiving */

    /* Mailboxes filled by the receive path, consumed by fmp_share_tick() */
    volatile uint8_t info_rx; /* a complete INFO arrived */
    volatile uint8_t end_rx; /* a complete END arrived */
    volatile uint8_t ack_rx; /* a DATA frame was written; ACK it */
    volatile uint8_t data_bad; /* DATA out of sync, oversized or after END */
    volatile uint8_t write_err; /* storage_file_write() failed */
    volatile uint8_t cancel_rx;
    volatile uint8_t link_lost;

    /* Contents of the INFO / END frames, filled by the parser before the flag */
    uint8_t info_index;
    uint8_t info_count;
    uint64_t info_size;
    uint64_t end_sent;
    uint64_t end_hash;
    uint8_t end_status;

    /* Bytes from the phone: callback -> ring -> parser */
    volatile uint8_t ring_head;
    volatile uint8_t ring_tail;
    uint8_t* ring; /* FMP_SHARE_RX_RING bytes */
    uint8_t* rx_buf; /* FMP_SHARE_PHONE_FRAME_MAX bytes */
    uint8_t rx_len;

    /* Receive folder, destination path and file name (receive mode only) */
    FmpShareRx* rx;

    /* Transport hooks (installed by fmp_share_link_start) */
    bool (*tx)(void* ctx, const uint8_t* frame, uint16_t len);
    void* tx_ctx;

    /* Firmware-only link handles, owned by fmp_share_ble.c */
    void* link_bt;
    void* link_profile;
} FmpShare;

typedef struct FmpApp {
    Gui* gui;
    ViewDispatcher* dispatcher;
    View* view;
    TextInput* text_input;
    NotificationApp* notifications;
    Storage* storage;

    FmpScreen screen;
    FmpSettings settings;

    uint8_t menu_index;
    uint8_t menu_top;

    /* action menu */
    uint8_t action_kind;
    uint8_t action_index;
    uint8_t action_top;
    uint8_t action_count;
    uint16_t action_ids[14];
    char action_title[24];
    FmpScreen action_return;

    FmpConfirmState confirm;
    FmpMessageState message;
    uint8_t conflict_index;
    uint8_t conflict_apply_all;

    /* context for item action menus and deferred confirmations */
    char action_path[FMP_PATH_MAX];
    uint8_t action_path_is_dir;
    FmpPathList pending_paths;
    uint8_t pending_permanent;
    uint8_t info_index;
    uint8_t info_top;
    uint8_t input_active;

    /* text input */
    uint8_t input_action;
    char input_buf[FMP_INPUT_MAX];
    char input_aux_path[FMP_PATH_MAX];
    uint8_t input_aux;
    FmpScreen input_return;

    FmpBrowseState browse;

    FmpQuickItem* quick; /* FMP_QUICK_MAX entries, allocated on first load */
    uint8_t quick_count;
    uint8_t quick_index;
    uint8_t quick_top;

    FmpFavItem* favs; /* FMP_FAV_MAX entries */
    uint8_t fav_count;
    uint8_t fav_index;
    uint8_t fav_top;

    FmpRecentItem* recent; /* FMP_RECENT_MAX entries */
    uint8_t recent_count;
    uint8_t recent_index;
    uint8_t recent_top;

    FmpHistoryItem history[FMP_HISTORY_MAX];
    uint8_t history_count;
    uint8_t history_index;
    uint8_t history_top;

    FmpPathList clip;
    uint8_t clip_mode;

    uint8_t select_active;
    uint8_t select_source; /* FmpScreenBrowse or FmpScreenResults */
    FmpPathList selected;

    uint8_t settings_index;
    uint8_t settings_top;
    uint8_t about_page;

    FmpSearchState search;
    FmpStorageState storage_scan;
    FmpDupState dup;
    FmpRecycleState recycle;
    FmpInfoState info;
    FmpScreen info_return;
    FmpTextState text;
    FmpScreen text_return;
    FmpEditorState editor;
    FmpScreen editor_return;
    FmpHexState hex;
    FmpScreen hex_return;
    FmpJob job;
    FmpShare share;
    FmpScreen share_return;
} FmpApp;

/* ------------------------------------------------------------------------- */
/* fmp_util.c                                                                */
/* ------------------------------------------------------------------------- */

void* fmp_zalloc(size_t size); /* zeroed, refuses requests that would starve the system */
bool fmp_quick_ensure(FmpApp* app);
bool fmp_favorites_ensure(FmpApp* app);
bool fmp_recent_ensure(FmpApp* app);
void fmp_list_init(FmpPathList* list, uint16_t limit);
bool fmp_list_push(FmpPathList* list, const char* path);
void fmp_list_free(FmpPathList* list);
bool fmp_list_contains(const FmpPathList* list, const char* path);
void fmp_list_copy(FmpPathList* dst, const FmpPathList* src, uint16_t limit);

void fmp_strlcpy(char* dst, const char* src, size_t dst_size);
void fmp_strlcat(char* dst, const char* src, size_t dst_size);
void fmp_trim(char* s);
char* fmp_trim_ptr(char* s);
void fmp_str_tolower(char* dst, const char* src, size_t dst_size);
bool fmp_str_icontains(const char* haystack, const char* needle);
const char* fmp_basename(const char* path);
void fmp_dirname(const char* path, char* out, size_t out_size);
bool fmp_path_join(char* out, size_t out_size, const char* dir, const char* name);
bool fmp_path_normalize(const char* in, char* out, size_t out_size);
bool fmp_path_valid(const char* path);
bool fmp_path_within_storage(const char* path);
bool fmp_path_on_ext(const char* path);
bool fmp_path_writable(const char* path);
bool fmp_path_is_descendant(const char* parent, const char* child);
bool fmp_dir_accepts_new_entries(const char* dir);
bool fmp_name_valid(const char* name);
bool fmp_name_is_hidden(const char* name);
bool fmp_path_exists(FmpApp* app, const char* path);
bool fmp_path_is_dir(FmpApp* app, const char* path);
bool fmp_unique_path(FmpApp* app, const char* wanted, char* out, size_t out_size);
bool fmp_unique_dir_entry(
    FmpApp* app,
    const char* dir,
    const char* base,
    char* out,
    size_t out_size);

FmpFileType fmp_type_from_name(const char* name, bool is_dir);
const char* fmp_type_label(FmpFileType type);
const char* fmp_type_short(FmpFileType type);
const char* fmp_ext(const char* name);
bool fmp_ext_in_list(const char* ext, const char* list);
bool fmp_ext_matches_type(const char* ext, uint8_t type_filter);

void fmp_human_size(uint64_t bytes, char* out, size_t out_size);
void fmp_format_date(uint32_t epoch, char* out, size_t out_size);
void fmp_format_time(uint32_t epoch, char* out, size_t out_size);
void fmp_fit_text(const char* src, char* out, size_t out_chars, uint8_t start_at_end);
void fmp_wrap_text(const char* src, char lines[][25], uint8_t max_lines, uint8_t width);
void fmp_hex_u32(uint32_t v, char* out, size_t out_size);
bool fmp_parse_offset(const char* text, uint32_t* out);

void fmp_settings_defaults(FmpSettings* s);
void fmp_settings_load(FmpApp* app);
void fmp_settings_save(FmpApp* app);

void fmp_quick_load(FmpApp* app);
void fmp_quick_save(FmpApp* app);
bool fmp_quick_add(
    FmpApp* app,
    const char* label,
    const char* path,
    const char* filter,
    const char* filter_label);
bool fmp_quick_remove_custom(FmpApp* app, uint8_t index);

void fmp_favorites_load(FmpApp* app);
void fmp_favorites_save(FmpApp* app);
bool fmp_favorites_add(FmpApp* app, const char* path, const char* label);
bool fmp_favorites_remove(FmpApp* app, uint8_t index);
void fmp_favorites_update_path(FmpApp* app, const char* old_path, const char* new_path);

void fmp_recent_load(FmpApp* app);
void fmp_recent_save(FmpApp* app);
void fmp_recent_add(FmpApp* app, const char* path);
bool fmp_recent_remove(FmpApp* app, uint8_t index);

void fmp_history_load(FmpApp* app);
void fmp_history_save(FmpApp* app);
void fmp_history_add(FmpApp* app, uint8_t type, uint16_t count, bool ok);
const char* fmp_history_label(uint8_t type);

uint32_t fmp_now(void);
void fmp_feedback(FmpApp* app, bool double_pulse);

/* ------------------------------------------------------------------------- */
/* fmp_scan.c                                                                */
/* ------------------------------------------------------------------------- */

void fmp_dir_cache_clear(FmpDirCache* cache);
bool fmp_dir_cache_load(FmpApp* app, const char* path, const char* filter_ext, FmpDirCache* cache);
const char* fmp_dir_item_name(const FmpDirCache* cache, uint16_t index);
void fmp_browse_load(FmpApp* app);
void fmp_browse_open(
    FmpApp* app,
    const char* path,
    FmpScreen origin,
    const char* filter_ext,
    const char* filter_label);
void fmp_browse_enter_dir(FmpApp* app, uint16_t index, bool save_position);
void fmp_browse_parent(FmpApp* app);
void fmp_browse_reload(FmpApp* app);

void fmp_scan_frames_free(FmpScanFrames** frames);
FmpScanFrames* fmp_scan_frames_alloc(FmpApp* app, const char* root);

void fmp_search_reset(FmpSearchState* s);
void fmp_search_free(FmpSearchState* s);
bool fmp_search_start(FmpApp* app);
void fmp_search_cancel(FmpApp* app);
void fmp_search_tick(FmpApp* app);
bool fmp_search_tick_needed(const FmpApp* app);
uint8_t fmp_search_type_count(void);
const char* fmp_search_type_label(uint8_t type);
const char* fmp_search_scope_label(uint8_t scope);
const char* fmp_search_size_label(uint8_t size);
const char* fmp_search_date_label(uint8_t date);

void fmp_storage_reset(FmpApp* app);
bool fmp_storage_largest_ensure(FmpApp* app);
void fmp_storage_free(FmpApp* app);
bool fmp_storage_start(FmpApp* app);
void fmp_storage_cancel(FmpApp* app);
void fmp_storage_tick(FmpApp* app);
bool fmp_storage_tick_needed(const FmpApp* app);

void fmp_dup_reset(FmpApp* app);
void fmp_dup_free(FmpApp* app);
bool fmp_dup_start(FmpApp* app);
void fmp_dup_cancel(FmpApp* app);
void fmp_dup_tick(FmpApp* app);
bool fmp_dup_tick_needed(const FmpApp* app);
uint64_t fmp_dup_recoverable(const FmpDupGroup* g);
bool fmp_dup_group_valid_paths(const FmpDupGroup* g);
FmpFileType fmp_type_from_path(const char* path);
bool fmp_dup_reverify_group(FmpApp* app, uint8_t group_idx);

void fmp_recycle_free(FmpApp* app);
void fmp_recycle_load(FmpApp* app);

bool fmp_text_open(FmpApp* app, const char* path);
bool fmp_text_build_page(FmpApp* app, uint16_t page, bool compute_total);
void fmp_text_toggle_lines(FmpApp* app);
bool fmp_text_find(FmpApp* app, const char* query, bool from_current);
void fmp_hex_open(FmpApp* app, const char* path);
/* Number of 16-byte pages for a file of `size` bytes (1 when empty). */
uint32_t fmp_hex_page_count(uint32_t size);
void fmp_hex_goto_page(FmpApp* app, uint32_t page);
void fmp_hex_load_page(FmpApp* app);
void fmp_info_load(FmpApp* app, const char* path);
void fmp_editor_unload(FmpApp* app);
bool fmp_editor_load(FmpApp* app, const char* path);
void fmp_editor_rebuild_lines(FmpApp* app);

/* ------------------------------------------------------------------------- */
/* fmp_ops.c                                                                 */
/* ------------------------------------------------------------------------- */

typedef struct {
    uint8_t choice; /* 1 keep both, 2 skip, 3 replace, 4 cancel */
    bool apply_all;
} FmpConflictReply;

uint64_t fmp_hash_update(uint64_t hash, const uint8_t* data, size_t len);
uint64_t fmp_tree_size(FmpApp* app, const char* path);

bool fmp_job_start(
    FmpApp* app,
    FmpJobKind kind,
    const char* dest_dir,
    const FmpPathList* roots,
    FmpScreen return_screen,
    bool return_reload);
void fmp_job_tick(FmpApp* app);
void fmp_job_cancel(FmpApp* app);
void fmp_job_free(FmpApp* app);
void fmp_job_conflict_reply(FmpApp* app, FmpConflictReply reply);
bool fmp_job_active(const FmpApp* app);
void fmp_job_status_line(const FmpApp* app, char* out, size_t out_size);
bool fmp_job_has_clipboard_work(const FmpApp* app);
void fmp_job_mark_clipboard(FmpApp* app);

bool fmp_clip_set(FmpApp* app, const FmpPathList* src, FmpClipMode mode);
void fmp_clip_clear(FmpApp* app);
bool fmp_clip_is_source(const FmpApp* app, const char* path);

bool fmp_op_create(
    FmpApp* app,
    bool folder,
    const char* name,
    const char* dir,
    char* err,
    size_t err_size);
bool fmp_op_rename(
    FmpApp* app,
    const char* src,
    const char* new_name,
    bool overwrite,
    char* err,
    size_t err_size);
bool fmp_op_select_ext(FmpApp* app, const char* ext_group, char* err, size_t err_size);
bool fmp_op_add_selected_to_favorites(FmpApp* app, uint8_t* added);
uint16_t fmp_op_toggle_selection(FmpApp* app, const char* path);
bool fmp_op_is_selected(const FmpApp* app, const char* path);
void fmp_op_select_all(FmpApp* app, uint8_t mode); /* 0 all, 1 none, 2 invert */
uint64_t fmp_op_selection_size(FmpApp* app, uint16_t* files, uint16_t* dirs);
void fmp_op_selection_clear(FmpApp* app);
bool fmp_op_batch_trash(FmpApp* app);
bool fmp_op_restore_bin_item(
    FmpApp* app,
    uint16_t index,
    uint8_t mode,
    char* err,
    size_t err_size); /* 0 plain,1 keep both,2 replace */
uint16_t fmp_op_restore_all(FmpApp* app, uint16_t* conflicts_kept, uint16_t* failed);
bool fmp_op_delete_bin_item(FmpApp* app, uint16_t index, char* err, size_t err_size);
uint16_t fmp_op_empty_bin(FmpApp* app, uint16_t* failed);
bool fmp_op_save_editor(FmpApp* app, char* err, size_t err_size);
bool fmp_op_editor_add_line(FmpApp* app, bool after);
bool fmp_op_editor_delete_line(FmpApp* app);
bool fmp_op_editor_set_line(
    FmpApp* app,
    uint16_t line,
    const char* text,
    char* err,
    size_t err_size);
bool fmp_op_dup_trash(FmpApp* app, bool permanent, char* err, size_t err_size);
bool fmp_op_quick_add_from_browse(
    FmpApp* app,
    const char* label,
    const char* path,
    char* err,
    size_t err_size);
uint8_t fmp_op_dup_selected_count(const FmpDupGroup* g);

/* ------------------------------------------------------------------------- */
/* fmp_share.c and fmp_share_ble.c (Receive from Phone)                       */
/* ------------------------------------------------------------------------- */

uint16_t fmp_share_crc16(const uint8_t* data, size_t len);
bool fmp_share_link_start(FmpApp* app);
void fmp_share_link_stop(FmpApp* app);
bool fmp_share_begin_receive(FmpApp* app, const char* dir, FmpScreen return_screen);
void fmp_share_tick(FmpApp* app);
void fmp_share_cancel(FmpApp* app);
void fmp_share_free(FmpApp* app);
bool fmp_share_active(const FmpApp* app);
#ifdef FMP_HOST_TEST
/* Fixed body lines of the phone screen, exposed so the host tests can check
 * that each one fits the 20-character width they are drawn in. */
extern const char* const fmp_send_text_lines[];
/* About screen pages (FMP_ABOUT_PAGES rows of FMP_ROWS + 1 lines, NULL
 * terminated), exposed so the host tests can check the 20-column fit. */
extern const char* const fmp_about_lines[FMP_ABOUT_PAGES][FMP_ROWS + 1];
#endif
const char* fmp_share_current_name(const FmpApp* app);
void fmp_share_rx(FmpApp* app, const uint8_t* data, size_t len);
void fmp_share_rx_enqueue(FmpApp* app, const uint8_t* data, size_t len);
void fmp_share_rx_drain(FmpApp* app);

/* ------------------------------------------------------------------------- */
/* fmp_ui.c and file_manager.c                                                */
/* ------------------------------------------------------------------------- */

void fmp_ui_draw(FmpApp* app, Canvas* canvas);
bool fmp_ui_input(FmpApp* app, InputEvent* event);
bool fmp_ui_custom(FmpApp* app, uint32_t event);
void fmp_ui_tick(FmpApp* app);
bool fmp_ui_needs_tick(const FmpApp* app);
void fmp_ui_input_done(FmpApp* app);
void fmp_ui_screen_enter(FmpApp* app, FmpScreen screen);

void fmp_action_menu_open(
    FmpApp* app,
    uint8_t kind,
    const char* title,
    FmpScreen return_screen,
    const uint16_t* ids,
    uint8_t count);
void fmp_confirm_open(
    FmpApp* app,
    uint8_t id,
    const char* title,
    const char* line1,
    const char* line2,
    const char* line3,
    const char* line4,
    const char* ok_label,
    FmpScreen return_screen,
    uint16_t arg);
void fmp_message_open(
    FmpApp* app,
    FmpScreen return_screen,
    const char* title,
    const char* l1,
    const char* l2,
    const char* l3,
    const char* l4,
    const char* l5);
void fmp_input_open(
    FmpApp* app,
    uint8_t action,
    const char* header,
    const char* initial,
    bool clear_default,
    FmpScreen return_screen);
void fmp_go_back(FmpApp* app);
void fmp_open_path(FmpApp* app, const char* path, FmpScreen return_screen);
void fmp_open_in_folder(FmpApp* app, const char* path, FmpScreen origin);
void fmp_start_paste(FmpApp* app);
void fmp_after_screen_refresh(FmpApp* app, FmpScreen screen);

void fmp_redraw(FmpApp* app);
void fmp_stop(FmpApp* app);
void fmp_text_input_begin(FmpApp* app, const char* header, const char* initial, bool clear_default);

#ifdef __cplusplus
}
#endif
