#pragma once

typedef enum {
    SubGhzCustomEventSceneDeleteSuccess,
    SubGhzCustomEventSceneSaveName,
    SubGhzCustomEventSceneSaveSuccess,
    SubGhzCustomEventSceneNeedSavingNext,
    SubGhzCustomEventSceneSettingBack,
    SubGhzCustomEventSceneSettingGps,
    SubGhzCustomEventSceneSettingRepeater,

    SubGhzCustomEventViewReceiverOK,
    SubGhzCustomEventViewReceiverOKLong,
    SubGhzCustomEventViewReceiverOKRelease,
    SubGhzCustomEventViewReceiverConfig,
    SubGhzCustomEventViewReceiverOffDisplay,
    SubGhzCustomEventViewReceiverUnlock,

    SubGhzCustomEventViewRepeaterStart,
    SubGhzCustomEventViewRepeaterStop,
} SubGhzCustomEvent;
