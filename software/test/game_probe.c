// Opt-in, headless-only integration instrumentation. Never linked into the board app.
// AI steers the selected human entry; lap counts and finish requests are untouched.
#include "Main/Race/race.h"
#include "Main/Race/race_setup_block.h"
#include "Main/Kart/karts.h"
#include "Main/Kart/kart_drift.h"
#include "Main/Kart/kart_ai_staff_roll_advance.h"
#include "Main/System/input_slots.h"
#include "Main/Item/item_objects_and_race_progress.h"
#include "Main/Item/item_pool.h"
#include "Main/Item/kart_items_collision_hits.h"

extern char *getenv(const char *);
extern void port_log(const char *, ...);
static unsigned run, last_frame;
static int ai_started, enabled=-1, last_lap=-1, last_status=-1;
static unsigned fixture_next, fixture_frame, last_effects;
static int fixture_pending=-1;
static unsigned fixture_kart;

static void item_fixture(unsigned frame, int index) {
    const char *s=getenv("MKDS_TEST_ITEMS");
    if(!s || s[0]!='1' || s[1] || !ai_started || !gKartItems || frame<800) return;
    static const int kinds[]={ITEM_INFO_KILLER, ITEM_INFO_GESSO, ITEM_INFO_TERESA,
        ITEM_INFO_KOURA_R_THREE, ITEM_INFO_STAR, ITEM_INFO_THUNDER};
    if(fixture_next>=sizeof(kinds)/sizeof(kinds[0]) || frame-fixture_frame<600) return;
    int kind=kinds[fixture_next];
    // Opponent Blooper/Lightning must affect the followed kart's view/state.
    int target=(kind==ITEM_INFO_GESSO || kind==ITEM_INFO_THUNDER) ? (index+1)%gKartCount : index;
    KartItems *items=&gKartItems[target];
    if(items->mHeldItem.mItemInfoIndex!=ITEM_INFO_NONE || items->mSlotState!=KART_ITEMS_SLOT_IDLE ||
       items->mActiveItem!=ITEM_INFO_NONE || items->mItemInUse.mObjectKind!=ITEM_OBJECT_KIND_NONE ||
       gRaceProgress->mKarts[index].mStatus!=RACE_PROGRESS_KART_STATUS_RACING) return;
    ItemPool *pool=&gItemPools[gItemInfos[kind].mObjectKind];
    if(pool->mLimit-pool->mReservedCount < (int)gItemInfos[kind].mObjectCount) return;
    // Inject only possession. The game's AI presses use; its normal item pool,
    // timers, collisions and rendering handle the effect and release.
    SetHeldItem(&items->mHeldItem,kind);
    fixture_pending=kind; fixture_kart=(unsigned)target; fixture_frame=frame; ++fixture_next;
    port_log("PROBE fixture-grant run=%u frame=%u kart=%d kind=%d injected=1",run,frame,target,kind);
}

static int test_enabled(void) {
    if(enabled<0) {
        const char *s=getenv("MKDS_TEST_AI");
        enabled=s && s[0]=='1' && !s[1];
        if(enabled) port_log("PROBE mode=cpu-driver test-only=1 no-finish-or-lap-overrides=1");
    }
    return enabled;
}
void zybo_test_race_tick(void) {
    if(!test_enabled() || !gRaceSetup || !gRaceProgress || !gKarts) return;
    // Menus reuse the race scene for award/demo/replay cameras. Leave their
    // existing controllers untouched; this harness drives actual races only.
    if(gRaceSetup->mRaceKind==RACE_KIND_DEMO || gRaceSetup->mRaceKind==RACE_KIND_REPLAY ||
       gRaceSetup->mRaceKind==RACE_KIND_AWARD || gRaceSetup->mRaceKind==RACE_KIND_STAFF_ROLL) return;
    unsigned frame=GetRaceUpdateFrames();
    if(!run || frame<last_frame) {
        ++run; ai_started=0; last_lap=last_status=-1;
        fixture_next=fixture_frame=last_effects=0; fixture_pending=-1;
    }
    last_frame=frame;
    int index=gRaceSetup->mEntryIndex;
    if(index<0 || index>=gKartCount) return;
    Kart *kart=GetKart(index);
    if(IsRaceStarted() && !ai_started) {
        CallKartAiSetup(kart->mAi,kart->mIndex);
        kart->mEntryFlags |= KART_ENTRY_CPU;
        gInputSlots[kart->mEntryIndex].mSourceKind=INPUT_SOURCE_REQUESTED_BITS;
        ai_started=1;
        port_log("PROBE ai-start run=%u course=%d kart=%d frame=%u",run,gRaceSetup->mCourseId,index,frame);
    }
    RaceProgressKart *p=&gRaceProgress->mKarts[index];
    item_fixture(frame,index);
    if(frame%120==0 || p->mLap!=last_lap || p->mStatus!=last_status || kart->mEffectFlags!=last_effects) {
        port_log("PROBE race run=%u course=%d frame=%u lap=%d checkpoint=%d status=%d finish_ms=%d effects=%08x",
            run,gRaceSetup->mCourseId,frame,p->mLap,p->mInOrderCheckpointNumber,p->mStatus,p->mFinishTimeMs,kart->mEffectFlags);
        last_lap=p->mLap; last_status=p->mStatus;
        last_effects=kart->mEffectFlags;
    }
}
void zybo_test_item_use(unsigned kart,int kind) {
    if(test_enabled()) port_log("PROBE item-use run=%u frame=%u kart=%u kind=%d",run,GetRaceUpdateFrames(),kart,kind);
    if(test_enabled() && kart==fixture_kart && kind==fixture_pending) {
        port_log("PROBE fixture-used run=%u frame=%u kart=%u kind=%d injected=1",run,GetRaceUpdateFrames(),kart,kind);
        fixture_pending=-1;
    }
}
