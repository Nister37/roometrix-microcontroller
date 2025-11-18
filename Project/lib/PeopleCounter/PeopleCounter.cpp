#include "PeopleCounter.h"

namespace people_counter {

// Constants copied from the original monolithic implementation (kept internal)
#ifndef MOUNT_MODE_OVERHEAD
#define MOUNT_MODE_SIDE
#endif

static const uint8_t ADDR_LEFT  = 0x2A;
static const uint8_t ADDR_RIGHT = 0x2B;

// Legacy timing placeholders
static const uint16_t PERIOD_LEFT_MS_DEFAULT  = 40;
static const uint16_t PERIOD_RIGHT_MS_DEFAULT = 45;

// Timing sets
static const uint32_t SIDE_BUDGET_US           = 18000;
static const uint16_t SIDE_PERIOD_LEFT_MS      = 22;
static const uint16_t SIDE_PERIOD_RIGHT_MS     = 22;
static const uint32_t OVERHEAD_BUDGET_US       = 33000;
static const uint16_t OVERHEAD_PERIOD_LEFT_MS  = 40;
static const uint16_t OVERHEAD_PERIOD_RIGHT_MS = 45;

// Presence detection
static const int HYST_MM                 = 80;
static const int DEBOUNCE_ON_SAMPLES     = 1;
static const int DEBOUNCE_OFF_SAMPLES    = 2;
static const int OVERHEAD_MIN_HEIGHT_MM  = 120;

// Timing windows (ms)
static const uint32_t JOIN_MAX_MS        = 600;
static const uint32_t SIMUL_SYNC_MS      = 100;
static const uint32_t MULTI_WINDOW_MS    = 900;
static const uint32_t VALLEY_GAP_MIN_MS  = 140;
static const uint32_t VALLEY_GAP_MAX_MS  = 500;
static const uint32_t BLOCK_MS           = 2000;
static const uint32_t UNBLOCK_MS         = 800;
static const uint32_t CDWN_MS            = 300;
static const uint32_t MAX_PASS_DURATION_MS = 6000;
static const int MOVEMENT_MIN_DEPTH_CHANGE_MM = 40;
static const uint32_t SALVAGE_WINDOW_MS  = 1800;
static const uint32_t IDLE_BASELINE_ADAPT_AFTER_MS = 2000;
static const float BASELINE_ADAPT_ALPHA  = 0.01f;
static const uint32_t ANTI_BOUNCE_WINDOW_MS = 2000;

// Fast pass and traversal validation
static const uint32_t FAST_PASS_MS = 280;
static const float    MIN_TRIP_DEPTH_FRAC = 0.55f;

// Additional blockers and suppression
static const uint32_t STILL_SIDE_MS = 900;
static const uint32_t RETURN_SUPPRESS_MS = 1200;
static const uint32_t HOLD_DEST_MS = 40;

// Blocked pass direction aid
static const int BLOCK_ORIGIN_BUMP_MM = 50;
static const int SECOND_FLOW_ORIGIN_BUMP_MM = 30;

// Candidate confirmation timing in BLOCKED
static const uint32_t BLK_CAND_CONFIRM_MS = 2000;
static const uint32_t BLK_CAND_EXPIRE_MS  = 3000;

// Second-person while BLOCKED guards
static const uint32_t SECOND_MIN_CLEAR_MS   = 300;
static const int      SECOND_RISE_MIN_MM    = 80;
static const uint32_t SECOND_COOLDOWN_MS    = 2000;
static const uint32_t SECOND_MIN_ACTIVE_MS  = 80;
static const uint32_t SECOND_MAX_ACTIVE_MS  = 2500;
static const uint32_t ORIGIN_STABLE_MS      = 150;

// BLOCKED helpers
static const int WATCH_STABLE_MAX_RISE_MM = 35;

// Filter defaults
static const int FILTER_MIN_MM = 50;
static const int FILTER_MAX_MM = 3500;
static const uint16_t FILTER_PUB_MS = 80;

// Utility valley tracker from original code
struct ValleyTracker {
    bool above = false;
    uint32_t lastValleyMs = 0;
    uint8_t valleyCount = 0;
    void reset() { above = false; lastValleyMs = 0; valleyCount = 0; }
    void update(uint32_t now, int depth, int thresh) {
        int vth = (int)(0.6f * thresh);
        bool cur = depth >= vth;
        if (cur && !above) {
            if (lastValleyMs == 0) { lastValleyMs = now; valleyCount = 1; }
            else {
                uint32_t gap = now - lastValleyMs;
                if (gap >= VALLEY_GAP_MIN_MS && gap <= VALLEY_GAP_MAX_MS) { valleyCount++; lastValleyMs = now; }
                else if (gap > VALLEY_GAP_MAX_MS) { valleyCount = 1; lastValleyMs = now; }
            }
        }
        above = cur;
    }
};

// Internal FSM implementation copied 1:1 from original DoorCounterFSM
class PeopleCounter::DoorCounterFSM {
public:
    enum State : uint8_t { IDLE = 0, LEFT_ACTIVE, RIGHT_ACTIVE, BOTH_ACTIVE, BLOCKED, COOLDOWN, SUPPRESSED };

    void reset() {
        st=IDLE; firstSide=0; tFirst=0; lastChange=0; blockedSince=0; bothSince=0;
        vL.reset(); vR.reset();
        minDepthL=99999; maxDepthL=0; minDepthR=99999; maxDepthR=0;
        peakDepthL=0; peakDepthR=0; tPeakL=0; tPeakR=0; combMaxDepth=0;
        domStartMs=0; domSide=0; samplesInBoth=0; initDepthL=0; initDepthR=0;
        pendValid=false; pendLtoR=false; pendDecideAt=0; pendDest='?'; pendDestThresh=0;
        blkActive=false; blkStart=0; blkWatch='?'; blkLastCount=0; blkPeak=0;
        blockOrigin=0; blockOriginSet=false;
        blkOriginStart=0; blkOriginMax=0;
        diffInit=false; lastDiff=0; crossDir=0; sumDepthL=0; sumDepthR=0;
        secondActive=false; secondStart=0; secondPeak=0;
        wPrevPresent=false; wLastClearStart=0; wMinSinceClear=99999; originPrevPresent=false; originStableSince=0; secondRefractUntil=0; wPrevDepth=0;
        wStartDepth=0; originFirstRiseAt=0; wFirstRiseAt=0; wBaseAtStart=0;
        soloActive=false; soloStart=0; soloPeak=0; soloBase=0; soloWatch='?';
        passActive=false; passStart=0; passPeak=0; passBase=0; passKindSecond=false;
        oActive=false; oStart=0; oPeak=0; oBase=0; oMinSinceStable=0;
        wRunMin=99999; oRunMin=99999; wRunMinSince=0; oRunMinSince=0;
        passOPeak=0; passOBase=0;
        blkLastFlow=0;
        lastIncompleteOrigin=0; lastIncompleteUntil=0;
        pendingCount=false; pendingEnter=false;
    }

    State state() const { return st; }
    const char* stateName() const {
        switch (st) {
            case IDLE: return "IDLE";
            case LEFT_ACTIVE: return "LEFT";
            case RIGHT_ACTIVE: return "RIGHT";
            case BOTH_ACTIVE: return "BOTH";
            case BLOCKED: return "BLOCKED";
            case COOLDOWN: return "COOLDOWN";
            case SUPPRESSED: return "SUPP";
        }
        return "?";
    }

    void tick(bool L, bool R, uint32_t now, int depthL, int depthR,
              int threshL, int threshR, uint32_t actL, uint32_t actR,
              uint32_t relL, uint32_t relR, const char** outReason,
              bool leftIsOutside,
              uint32_t& enterCountRef,
              uint32_t& exitCountRef,
              int32_t& occupancyDeltaRef);

private:
    State st=IDLE; char firstSide=0; uint32_t tFirst=0; uint32_t lastChange=0; uint32_t blockedSince=0; uint32_t bothSince=0;
    ValleyTracker vL; ValleyTracker vR;
    int minDepthL=99999,maxDepthL=0,minDepthR=99999,maxDepthR=0;
    int peakDepthL=0,peakDepthR=0; uint32_t tPeakL=0,tPeakR=0; int combMaxDepth=0;
    uint32_t domStartMs=0; char domSide=0; uint16_t samplesInBoth=0; int initDepthL=0, initDepthR=0;
    bool pendValid=false; bool pendLtoR=false; uint32_t pendDecideAt=0; char pendDest='?'; int pendDestThresh=0;
    bool blkActive=false; uint32_t blkStart=0; char blkWatch='?'; uint32_t blkLastCount=0; int blkPeak=0;
    char blockOrigin=0; bool blockOriginSet=false;
    int blkOriginStart=0; int blkOriginMax=0;
    bool blkCand=false; bool blkCandEntering=false; uint32_t blkCandSetAt=0;
    bool diffInit=false; int lastDiff=0; char crossDir=0; long sumDepthL=0; long sumDepthR=0;
    bool secondActive=false; uint32_t secondStart=0; int secondPeak=0;
    bool wPrevPresent=false; uint32_t wLastClearStart=0; int wMinSinceClear=99999; bool originPrevPresent=false; uint32_t originStableSince=0; uint32_t secondRefractUntil=0; int wPrevDepth=0;
    uint32_t blkOriginPeakAt=0; uint32_t blkWatchPeakAt=0;
    int wStartDepth=0; uint32_t originFirstRiseAt=0; uint32_t wFirstRiseAt=0; int wBaseAtStart=0;
    bool soloActive=false; uint32_t soloStart=0; int soloPeak=0; int soloBase=0; char soloWatch='?';
    bool passActive=false; uint32_t passStart=0; int passPeak=0; int passBase=0; bool passKindSecond=false;
    bool oActive=false; uint32_t oStart=0; int oPeak=0; int oBase=0; int oMinSinceStable=0;
    int wRunMin=99999; int oRunMin=99999; uint32_t wRunMinSince=0; uint32_t oRunMinSince=0;
    int passOPeak=0; int passOBase=0;
    uint32_t blkLastFlow=0;
    char lastIncompleteOrigin=0; uint32_t lastIncompleteUntil=0;
    bool pendingCount=false; bool pendingEnter=false;

    void initMovement(int dL,int dR){ minDepthL=maxDepthL=dL; minDepthR=maxDepthR=dR; peakDepthL=peakDepthR=0; tPeakL=tPeakR=0; combMaxDepth=0; samplesInBoth=0;
        diffInit=false; lastDiff=0; crossDir=0; sumDepthL=0; sumDepthR=0; }
    void updateMovement(int dL,int dR){ if(dL<minDepthL)minDepthL=dL; if(dL>maxDepthL)maxDepthL=dL; if(dR<minDepthR)minDepthR=dR; if(dR>maxDepthR)maxDepthR=dR; }
    bool movementIsSmall() const { return (maxDepthL-minDepthL)<MOVEMENT_MIN_DEPTH_CHANGE_MM && (maxDepthR-minDepthR)<MOVEMENT_MIN_DEPTH_CHANGE_MM; }
};

// FSM tick implementation (full copy from original, adapted to use parameters)
void PeopleCounter::DoorCounterFSM::tick(bool L, bool R, uint32_t now, int depthL, int depthR,
                                         int threshL, int threshR, uint32_t actL, uint32_t actR,
                                         uint32_t relL, uint32_t relR, const char** outReason,
                                         bool leftIsOutside,
                                         uint32_t& enterCountRef,
                                         uint32_t& exitCountRef,
                                         int32_t& occupancyDeltaRef) {
    // Helper lambdas for direction mapping (using parameter leftIsOutside)
    auto mapLRtoEnter = [leftIsOutside](bool ltor) {
        return (ltor == leftIsOutside);
    };
    auto mapOriginLeftToEnter = [leftIsOutside](bool originLeft) {
        return (originLeft == leftIsOutside);
    };

    const char* reason = nullptr;

    // Anti-bounce: check if we should ignore this movement
    bool inAntiBounceWindow = (lastIncompleteOrigin != 0 && lastIncompleteUntil > now);

    switch (st) {
        case IDLE:
            if (L || R) {
                // Check anti-bounce: if incomplete pass was from same origin, ignore
                if (inAntiBounceWindow) {
                    char currentOrigin = (L && !R) ? 'L' : (R && !L) ? 'R' : 'S';
                    if (currentOrigin == lastIncompleteOrigin) {
                        // This is likely a return/bounce - ignore it
                        reason = "ANTI-BOUNCE IGNORE";
                        break;
                    }
                }

                if (L && R) {
                    st = BOTH_ACTIVE;
                    lastChange = now;
                    tFirst = now;
                    bothSince = now;
                    firstSide = 'S';
                    reason = "IDLE->BOTH";
                    initMovement(depthL, depthR);
                    if (actL && actR) {
                        uint32_t diff = (actL > actR ? actL - actR : actR - actL);
                        if (diff > 0 && diff <= SIMUL_SYNC_MS) firstSide = (actL < actR ? 'L' : 'R');
                    }
                    if (firstSide == 'S') {
                        if (depthL > depthR + 20) firstSide = 'L';
                        else if (depthR > depthL + 20) firstSide = 'R';
                    }
                } else if (L) {
                    st = LEFT_ACTIVE;
                    lastChange = now;
                    tFirst = now;
                    firstSide = 'L';
                    reason = "IDLE->LEFT";
                } else {
                    st = RIGHT_ACTIVE;
                    lastChange = now;
                    tFirst = now;
                    firstSide = 'R';
                    reason = "IDLE->RIGHT";
                }
            }
            break;

        case LEFT_ACTIVE:
            if (L && now - tFirst >= BLOCK_MS) {
                st = BLOCKED;
                blockedSince = now;
                lastChange = now;
                reason = "LEFT->BLOCKED";
                domSide = 'L';
                blkWatch = 'R';
                blkActive = false;
                blkPeak = 0;
                blkStart = now;
                blockOrigin = 'L';
                blockOriginSet = true;
                wPrevPresent = R;
                wLastClearStart = R ? 0 : now;
                wMinSinceClear = 99999;
                originPrevPresent = true;
                originStableSince = now;
                secondRefractUntil = now;
                secondActive = false;
                secondPeak = 0;
                secondStart = 0;
                wPrevDepth = depthR;
                wRunMin = depthR;
                wRunMinSince = now;
                oRunMin = depthL;
                oRunMinSince = now;
                break;
            }
            if (R) {
                if (now - tFirst <= JOIN_MAX_MS) {
                    st = BOTH_ACTIVE;
                    lastChange = now;
                    bothSince = now;
                    reason = "LEFT->BOTH";
                    initMovement(depthL, depthR);
                } else {
                    st = IDLE;
                    lastChange = now;
                    reason = "LEFT timeout";
                }
            } else if (!L) {
                st = IDLE;
                lastChange = now;
                reason = "LEFT drop";
            }
            break;

        case RIGHT_ACTIVE:
            if (R && now - tFirst >= BLOCK_MS) {
                st = BLOCKED;
                blockedSince = now;
                lastChange = now;
                reason = "RIGHT->BLOCKED";
                domSide = 'R';
                blkWatch = 'L';
                blkActive = false;
                blkPeak = 0;
                blkStart = now;
                blockOrigin = 'R';
                blockOriginSet = true;
                wPrevPresent = L;
                wLastClearStart = L ? 0 : now;
                wMinSinceClear = 99999;
                originPrevPresent = true;
                originStableSince = now;
                secondRefractUntil = now;
                secondActive = false;
                secondPeak = 0;
                secondStart = 0;
                wPrevDepth = depthL;
                wRunMin = depthL;
                wRunMinSince = now;
                oRunMin = depthR;
                oRunMinSince = now;
                break;
            }
            if (L) {
                if (now - tFirst <= JOIN_MAX_MS) {
                    st = BOTH_ACTIVE;
                    lastChange = now;
                    bothSince = now;
                    reason = "RIGHT->BOTH";
                    initMovement(depthL, depthR);
                } else {
                    st = IDLE;
                    lastChange = now;
                    reason = "RIGHT timeout";
                }
            } else if (!R) {
                st = IDLE;
                lastChange = now;
                reason = "RIGHT drop";
            }
            break;

        case BOTH_ACTIVE: {
            vL.update(now, depthL, threshL);
            vR.update(now, depthR, threshR);
            updateMovement(depthL, depthR);
            if (++samplesInBoth == 1) {
                initDepthL = depthL;
                initDepthR = depthR;
            }
            if (depthL + depthR > combMaxDepth) combMaxDepth = depthL + depthR;
            if (depthL > peakDepthL + 10) {
                peakDepthL = depthL;
                tPeakL = now;
            }
            if (depthR > peakDepthR + 10) {
                peakDepthR = depthR;
                tPeakR = now;
            }
            sumDepthL += depthL;
            sumDepthR += depthR;
            {
                int curDiff = depthL - depthR;
                static const int CROSS_HYST = 25;
                if (!diffInit) {
                    diffInit = true;
                    lastDiff = curDiff;
                } else {
                    if (crossDir == 0) {
                        if (lastDiff > CROSS_HYST && curDiff < -CROSS_HYST) crossDir = 'L';
                        else if (lastDiff < -CROSS_HYST && curDiff > CROSS_HYST) crossDir = 'R';
                    }
                    if (abs(curDiff) > (CROSS_HYST / 2)) lastDiff = curDiff;
                }
            }
            uint32_t dur = now - bothSince;
            bool leftDom = depthL >= (threshL * 4) / 5 && depthR <= (threshR * 3) / 5;
            bool rightDom = depthR >= (threshR * 4) / 5 && depthL <= (threshL * 3) / 5;
            if (leftDom) {
                if (domSide != 'L') {
                    domSide = 'L';
                    domStartMs = now;
                } else if (now - domStartMs >= STILL_SIDE_MS) {
                    st = BLOCKED;
                    blockedSince = now;
                    lastChange = now;
                    reason = "BLOCK SIDE L";
                    blkActive = false;
                    blkWatch = 'R';
                    blkPeak = 0;
                    blkStart = now;
                    wPrevPresent = (bool)R;
                    wLastClearStart = R ? 0 : now;
                    wMinSinceClear = 99999;
                    originPrevPresent = true;
                    originStableSince = now;
                    secondRefractUntil = now;
                    secondActive = false;
                    secondPeak = 0;
                    secondStart = 0;
                    wPrevDepth = depthR;
                    wRunMin = depthR;
                    wRunMinSince = now;
                    oRunMin = depthL;
                    oRunMinSince = now;
                    break;
                }
            } else if (rightDom) {
                if (domSide != 'R') {
                    domSide = 'R';
                    domStartMs = now;
                } else if (now - domStartMs >= STILL_SIDE_MS) {
                    st = BLOCKED;
                    blockedSince = now;
                    lastChange = now;
                    reason = "BLOCK SIDE R";
                    blkActive = false;
                    blkWatch = 'L';
                    blkPeak = 0;
                    blkStart = now;
                    wPrevPresent = (bool)L;
                    wLastClearStart = L ? 0 : now;
                    wMinSinceClear = 99999;
                    originPrevPresent = true;
                    originStableSince = now;
                    secondRefractUntil = now;
                    secondActive = false;
                    secondPeak = 0;
                    secondStart = 0;
                    wPrevDepth = depthL;
                    wRunMin = depthL;
                    wRunMinSince = now;
                    oRunMin = depthR;
                    oRunMinSince = now;
                    break;
                }
            } else {
                domSide = 0;
                domStartMs = now;
            }
            if (dur >= BLOCK_MS && movementIsSmall()) {
                blockOrigin = (firstSide && firstSide != 'S') ? firstSide : (depthL >= depthR ? 'L' : 'R');
                blockOriginSet = true;
                st = BLOCKED;
                blockedSince = now;
                lastChange = now;
                reason = "BOTH->BLOCKED still";
                blkActive = false;
                domSide = blockOrigin;
                blkWatch = (domSide == 'L' ? 'R' : 'L');
                blkPeak = 0;
                blkStart = now;
                wPrevPresent = (blkWatch == 'L' ? (bool)L : (bool)R);
                wLastClearStart = (blkWatch == 'L' ? (L ? 0 : now) : (R ? 0 : now));
                wMinSinceClear = 99999;
                originPrevPresent = true;
                originStableSince = now;
                secondRefractUntil = now;
                secondActive = false;
                secondPeak = 0;
                secondStart = now;
                wPrevDepth = (blkWatch == 'L' ? depthL : depthR);
                wRunMin = (blkWatch == 'L' ? depthL : depthR);
                wRunMinSince = now;
                oRunMin = (blkWatch == 'L' ? depthR : depthL);
                oRunMinSince = now;
                break;
            }
            if (dur >= MAX_PASS_DURATION_MS) {
                blockOrigin = (firstSide && firstSide != 'S') ? firstSide : (depthL >= depthR ? 'L' : 'R');
                blockOriginSet = true;
                st = BLOCKED;
                blockedSince = now;
                lastChange = now;
                reason = "BOTH->BLOCKED timeout";
                blkActive = false;
                domSide = blockOrigin;
                blkWatch = (domSide == 'L' ? 'R' : 'L');
                blkPeak = 0;
                blkStart = now;
                wPrevPresent = (blkWatch == 'L' ? (bool)L : (bool)R);
                wLastClearStart = (blkWatch == 'L' ? (L ? 0 : now) : (R ? 0 : now));
                wMinSinceClear = 99999;
                originPrevPresent = true;
                originStableSince = now;
                secondRefractUntil = now;
                secondActive = false;
                secondPeak = 0;
                secondStart = now;
                wPrevDepth = (blkWatch == 'L' ? depthL : depthR);
                wRunMin = (blkWatch == 'L' ? depthL : depthR);
                wRunMinSince = now;
                oRunMin = (blkWatch == 'L' ? depthR : depthL);
                oRunMinSince = now;
                break;
            }
            bool originLeft = (firstSide == 'L');
            bool originRight = (firstSide == 'R');
            bool droppedOrigin = (originLeft && !L && R) || (originRight && !R && L);
            if (!L && !R) {
                if (dur <= FAST_PASS_MS && combMaxDepth >= (int)((threshL + threshR) * MIN_TRIP_DEPTH_FRAC)) {
                    int scoreLR = 0;
                    int scoreRL = 0;
                    if (crossDir == 'L') {
                        scoreLR += 2;
                    } else if (crossDir == 'R') {
                        scoreRL += 2;
                    }
                    if (actL && actR) {
                        if (actL + 5 < actR) scoreLR += 1;
                        else if (actR + 5 < actL) scoreRL += 1;
                    }
                    if (tPeakL != 0 && tPeakR != 0) {
                        if (tPeakL + 8 < tPeakR) scoreLR += 1;
                        else if (tPeakR + 8 < tPeakL) scoreRL += 1;
                    }
                    if (sumDepthL || sumDepthR) {
                        if (sumDepthR > sumDepthL + 200) {
                            scoreLR += 1;
                        } else if (sumDepthL > sumDepthR + 200) {
                            scoreRL += 1;
                        }
                    }
                    int maxScore = std::max(scoreLR, scoreRL);
                    int diffScore = abs(scoreLR - scoreRL);
                    if (maxScore >= 2 && diffScore >= 1) {
                        bool ltor = (scoreLR > scoreRL);
                        bool entering = mapLRtoEnter(ltor);
                        pendingCount = true;
                        pendingEnter = entering;
                        reason = entering ? "SPRINT ENTER" : "SPRINT EXIT";
                        st = COOLDOWN;
                        lastChange = now;
                        vL.reset();
                        vR.reset();
                        break;
                    } else {
                        pendValid = true;
                        pendLtoR = (scoreLR > scoreRL);
                        pendDest = (pendLtoR ? 'R' : 'L');
                        pendDestThresh = std::max(threshL, threshR);
                        pendDecideAt = now + HOLD_DEST_MS;
                        st = SUPPRESSED;
                        lastChange = now;
                        reason = "PENDING SPRINT DECIDE";
                        break;
                    }
                }
            }
            if (droppedOrigin) {
                int destThresh = originLeft ? threshR : threshL;
                int destMax = originLeft ? maxDepthR : maxDepthL;
                int historicalMin = (destThresh * 55) / 100;
                if (destMax >= historicalMin) {
                    bool entering = mapOriginLeftToEnter(originLeft);
                    pendingCount = true;
                    pendingEnter = entering;
                    reason = (dur <= FAST_PASS_MS) ? (entering ? "FAST ENTER" : "FAST EXIT") : (entering ? "ENTER" : "EXIT");
                    st = COOLDOWN;
                    lastChange = now;
                    vL.reset();
                    vR.reset();
                } else {
                    bool fastPass = (dur <= FAST_PASS_MS);
                    int destDepth = originLeft ? depthR : depthL;
                    int earlyMin = fastPass ? (destThresh * 70) / 100 : (destThresh * 65) / 100;
                    if (destDepth >= earlyMin) {
                        bool entering = mapOriginLeftToEnter(originLeft);
                        pendingCount = true;
                        pendingEnter = entering;
                        reason = fastPass ? (entering ? "FAST ENTER" : "FAST EXIT") : (entering ? "ENTER" : "EXIT");
                        st = COOLDOWN;
                        lastChange = now;
                        vL.reset();
                        vR.reset();
                    } else {
                        if (fastPass && (originLeft ? R : L)) {
                            int ultraMin = (destThresh * 50) / 100;
                            if (destDepth >= ultraMin) {
                                bool entering = mapOriginLeftToEnter(originLeft);
                                pendingCount = true;
                                pendingEnter = entering;
                                reason = entering ? "ULTRA FAST ENTER" : "ULTRA FAST EXIT";
                                st = COOLDOWN;
                                lastChange = now;
                                vL.reset();
                                vR.reset();
                            } else {
                                pendValid = true;
                                pendLtoR = originLeft;
                                pendDest = originLeft ? 'R' : 'L';
                                pendDestThresh = destThresh;
                                pendDecideAt = now + HOLD_DEST_MS;
                                st = SUPPRESSED;
                                lastChange = now;
                                reason = "PENDING DECIDE";
                            }
                        } else {
                            pendValid = true;
                            pendLtoR = originLeft;
                            pendDest = originLeft ? 'R' : 'L';
                            pendDestThresh = destThresh;
                            pendDecideAt = now + HOLD_DEST_MS;
                            st = SUPPRESSED;
                            lastChange = now;
                            reason = "PENDING DECIDE";
                        }
                    }
                }
            } else if (!L && !R) {
                // Mark this as incomplete pass - remember origin to prevent bounce
                if (firstSide == 'L' || firstSide == 'R') {
                    lastIncompleteOrigin = firstSide;
                    lastIncompleteUntil = now + ANTI_BOUNCE_WINDOW_MS;
                } else if (crossDir == 'L' || crossDir == 'R') {
                    // Use crossDir as fallback
                    lastIncompleteOrigin = (crossDir == 'L') ? 'L' : 'R';
                    lastIncompleteUntil = now + ANTI_BOUNCE_WINDOW_MS;
                }
                st = IDLE;
                lastChange = now;
                reason = "BOTH drop";
                vL.reset();
                vR.reset();
            }
            break;
        }

        case SUPPRESSED: {
            if (!pendValid) {
                st = IDLE;
                lastChange = now;
                reason = "SUPP INVALID";
                break;
            }
            bool destPresent = (pendDest == 'L') ? L : R;
            int destDepth = (pendDest == 'L') ? depthL : depthR;
            if (!destPresent) {
                st = IDLE;
                lastChange = now;
                reason = "SUPP CANCEL";
                pendValid = false;
                break;
            }
            int strongMin = (pendDestThresh * 70) / 100;
            if (destDepth >= strongMin) {
                bool entering = mapLRtoEnter(pendLtoR);
                pendingCount = true;
                pendingEnter = entering;
                reason = entering ? "FAST ENTER" : "FAST EXIT";
                st = COOLDOWN;
                lastChange = now;
                pendValid = false;
                vL.reset();
                vR.reset();
                break;
            }
            if ((int32_t)(now - (int32_t)pendDecideAt) >= 0) {
                int finalMin = (pendDestThresh * 55) / 100;
                bool entering = mapLRtoEnter(pendLtoR);
                if (destDepth >= finalMin) {
                    pendingCount = true;
                    pendingEnter = entering;
                    reason = entering ? "ENTER" : "EXIT";
                    st = COOLDOWN;
                    lastChange = now;
                    pendValid = false;
                    vL.reset();
                    vR.reset();
                } else {
                    st = IDLE;
                    lastChange = now;
                    reason = "SUPP HESIT";
                    pendValid = false;
                    vL.reset();
                    vR.reset();
                }
            }
            break;
        }

        case BLOCKED: {
            char origin = blockOriginSet ? blockOrigin : (domSide ? domSide : firstSide);
            char watch = blkWatch;
            if (watch == '?' && origin) {
                watch = (origin == 'L' ? 'R' : 'L');
                blkWatch = watch;
            }
            int wDepth = (watch == 'L') ? depthL : depthR;
            int wThresh = (watch == 'L') ? threshL : threshR;
            bool wPresent = (watch == 'L') ? L : R;
            bool originPresent = origin ? (origin == 'L' ? L : R) : (L || R);
            if (origin && !originPresent && !passActive && !oActive) {
                if (reason == nullptr) reason = "BLOCK WAVER";
                blockOriginSet = false;
                blkLastFlow = 0;
            }
            int originDepth = (origin == 'L') ? depthL : depthR;
            uint32_t nowMs = now;
            int oThresh = (origin == 'L') ? threshL : threshR;
            static const int MIN_ABS_DEPTH_MM = 90;
            if (wDepth < wRunMin) {
                wRunMin = wDepth;
                wRunMinSince = (wRunMinSince == 0 ? nowMs : wRunMinSince);
            }
            if (originDepth < oRunMin) {
                oRunMin = originDepth;
                oRunMinSince = (oRunMinSince == 0 ? nowMs : oRunMinSince);
            }
            if (originPresent) {
                if (!originPrevPresent) {
                    originPrevPresent = true;
                    originStableSince = nowMs;
                }
            } else {
                originPrevPresent = false;
                originStableSince = 0;
            }
            if (originPresent) {
                if (oMinSinceStable == 0 || originDepth < oMinSinceStable) oMinSinceStable = originDepth;
            } else {
                oMinSinceStable = 0;
            }
            if (!wPresent) {
                if (wPrevPresent) {
                    wLastClearStart = nowMs;
                    wMinSinceClear = 99999;
                }
                if (wDepth < wMinSinceClear) wMinSinceClear = wDepth;
                wPrevPresent = false;
            } else {
                wPrevPresent = true;
            }
            if (originPresent) {
                blkLastFlow = nowMs;
                bool originStable = (originStableSince != 0) && (nowMs - originStableSince >= ORIGIN_STABLE_MS);
                bool clearLongEnough = (wLastClearStart != 0) && (nowMs - wLastClearStart >= SECOND_MIN_CLEAR_MS);
                int baseRefSecond = clearLongEnough ? (wMinSinceClear == 99999 ? 0 : wMinSinceClear) : wPrevDepth;
                int riseSecond = wDepth - baseRefSecond;
                bool cooldownOkSecond = (nowMs - blkLastCount) >= SECOND_COOLDOWN_MS;
                if (!secondActive && !passActive && wPresent && originStable && clearLongEnough && cooldownOkSecond && (wDepth >= MIN_ABS_DEPTH_MM) && riseSecond >= SECOND_RISE_MIN_MM) {
                    secondActive = true;
                    secondStart = nowMs;
                    secondPeak = wDepth;
                    passKindSecond = true;
                    passActive = true;
                    passStart = nowMs;
                    passPeak = wDepth;
                    passBase = baseRefSecond;
                    passOBase = std::min(oRunMin, originDepth);
                    passOPeak = originDepth;
                }
            }
            if (originPresent && !passActive && wPresent) {
                bool originStable = (originStableSince != 0) && (nowMs - originStableSince >= ORIGIN_STABLE_MS);
                bool clearLongEnough = (wLastClearStart != 0) && (nowMs - wLastClearStart >= SECOND_MIN_CLEAR_MS);
                bool isContinuation = !clearLongEnough;
                int baseRefCont = wRunMin;
                if (wMinSinceClear != 99999) baseRefCont = std::min(baseRefCont, wMinSinceClear);
                baseRefCont = std::min(baseRefCont, wPrevDepth);
                int riseCont = wDepth - baseRefCont;
                if (originStable && isContinuation && (wDepth >= MIN_ABS_DEPTH_MM) && riseCont >= 55) {
                    passActive = true;
                    passStart = nowMs;
                    passPeak = wDepth;
                    passBase = baseRefCont;
                    passKindSecond = false;
                    passOBase = std::min(oRunMin, originDepth);
                    passOPeak = originDepth;
                }
            }
            if (passActive) {
                if (wDepth > passPeak) passPeak = wDepth;
                if (originDepth > passOPeak) passOPeak = originDepth;
                bool ended = (!wPresent) || ((passPeak - wDepth) >= 80) || (wDepth <= (wThresh * 50) / 100);
                bool timeout = (nowMs - passStart) > (passKindSecond ? SECOND_MAX_ACTIVE_MS : 1200);
                if (ended || timeout) {
                    bool durOk = (nowMs - passStart) >= SECOND_MIN_ACTIVE_MS;
                    int ampRef = std::max(passBase, (wThresh * 60) / 100);
                    bool ampOk = (passPeak - ampRef) >= (passKindSecond ? SECOND_RISE_MIN_MM : 70);
                    bool cooldownOk = (nowMs - blkLastCount) >= SECOND_COOLDOWN_MS;
                    bool absOk = (passPeak >= MIN_ABS_DEPTH_MM);
                    if (durOk && ampOk && cooldownOk && absOk) {
                        int oAmpRef = std::max(passOBase, (oThresh * 60) / 100);
                        int oRise = passOPeak - oAmpRef;
                        bool towardsOrigin = oRise >= BLOCK_ORIGIN_BUMP_MM;
                        bool meetsSecondFlow = !passKindSecond || oRise >= SECOND_FLOW_ORIGIN_BUMP_MM || towardsOrigin;
                        if (meetsSecondFlow) {
                            bool ltor;
                            if (towardsOrigin) {
                                ltor = (watch == 'L');
                            } else {
                                ltor = (origin == 'L');
                            }
                            bool entering = mapLRtoEnter(ltor);
                            if (entering) {
                                enterCountRef++;
                                occupancyDeltaRef++;
                                reason = passKindSecond ? "BLOCK SECOND ENTER" : "BLOCK PASS ENTER";
                            } else {
                                exitCountRef++;
                                occupancyDeltaRef--;
                                reason = passKindSecond ? "BLOCK SECOND EXIT" : "BLOCK PASS EXIT";
                            }
                            blkLastCount = nowMs;
                        }
                    }
                    passActive = false;
                    passPeak = 0;
                    passStart = 0;
                    passBase = 0;
                    secondActive = false;
                    secondPeak = 0;
                    secondStart = 0;
                    passKindSecond = false;
                    passOPeak = 0;
                    passOBase = 0;
                }
            }
            int wRiseFromMin = wDepth - wRunMin;
            if (originPresent) {
                if (!oActive) {
                    bool originStable = (originStableSince != 0) && (nowMs - originStableSince >= ORIGIN_STABLE_MS);
                    bool cooldownOk = (nowMs - blkLastCount) >= SECOND_COOLDOWN_MS;
                    int baseRef = std::min(oRunMin, originDepth);
                    int rise = originDepth - baseRef;
                    bool watchStable = (!wPresent) || (wRiseFromMin <= WATCH_STABLE_MAX_RISE_MM);
                    if (originStable && cooldownOk && watchStable && (originDepth >= MIN_ABS_DEPTH_MM) && rise >= SECOND_RISE_MIN_MM) {
                        oActive = true;
                        oStart = nowMs;
                        oPeak = originDepth;
                        oBase = baseRef;
                    }
                } else {
                    if (originDepth > oPeak) oPeak = originDepth;
                    bool ended = (!originPresent) || ((oPeak - originDepth) >= 80) || (originDepth <= oBase + 25) || ((nowMs - oStart) > SECOND_MAX_ACTIVE_MS);
                    if (ended) {
                        bool durOk = (nowMs - oStart) >= SECOND_MIN_ACTIVE_MS;
                        int ampRef = std::max(oBase, (oThresh * 60) / 100);
                        bool ampOk = (oPeak - ampRef) >= SECOND_RISE_MIN_MM;
                        bool cooldownOk = (nowMs - blkLastCount) >= SECOND_COOLDOWN_MS;
                        bool absOk = (oPeak >= MIN_ABS_DEPTH_MM);
                        if (durOk && ampOk && cooldownOk && absOk) {
                            bool entering = mapOriginLeftToEnter(origin == 'L');
                            if (entering) {
                                enterCountRef++;
                                reason = "BLOCK SECOND ENTER";
                            } else {
                                exitCountRef++;
                                reason = "BLOCK SECOND EXIT";
                            }
                            blkLastCount = nowMs;
                        }
                        oActive = false;
                        oPeak = 0;
                        oBase = 0;
                        oStart = 0;
                    }
                }
            } else {
                if (oActive) {
                    oActive = false;
                    oPeak = 0;
                    oBase = 0;
                    oStart = 0;
                }
            }
            if (!L && !R && now - blockedSince >= UNBLOCK_MS) {
                if (blkCand && (now - blkCandSetAt) <= BLK_CAND_CONFIRM_MS) {
                    if (blkCandEntering) {
                        enterCountRef++;
                        occupancyDeltaRef++;
                        reason = "BLOCK CONF ENTER";
                    } else {
                        exitCountRef++;
                        occupancyDeltaRef--;
                        reason = "BLOCK CONF EXIT";
                    }
                    blkLastCount = now;
                } else {
                    if (passActive) {
                        int ampRef = std::max(passBase, (wThresh * 60) / 100);
                        bool ampOk = (passPeak - ampRef) >= (passKindSecond ? SECOND_RISE_MIN_MM : 70);
                        if (ampOk && (now - passStart) >= SECOND_MIN_ACTIVE_MS && (now - blkLastCount) >= SECOND_COOLDOWN_MS && (passPeak >= MIN_ABS_DEPTH_MM)) {
                            int oAmpRef = std::max(passOBase, (oThresh * 60) / 100);
                            int oRise = passOPeak - oAmpRef;
                            bool towardsOrigin = oRise >= BLOCK_ORIGIN_BUMP_MM;
                            bool meetsSecondFlow = !passKindSecond || oRise >= SECOND_FLOW_ORIGIN_BUMP_MM || towardsOrigin;
                            if (meetsSecondFlow) {
                                bool ltor;
                                if (towardsOrigin) {
                                    ltor = (watch == 'L');
                                } else {
                                    ltor = (origin == 'L');
                                }
                                bool entering = mapLRtoEnter(ltor);
                                if (entering) {
                                    enterCountRef++;
                                    occupancyDeltaRef++;
                                    reason = passKindSecond ? "BLOCK SECOND ENTER" : "BLOCK PASS ENTER";
                                } else {
                                    exitCountRef++;
                                    occupancyDeltaRef--;
                                    reason = passKindSecond ? "BLOCK SECOND EXIT" : "BLOCK PASS EXIT";
                                }
                                blkLastCount = now;
                            }
                        }
                    } else if (oActive) {
                        int ampRef = std::max(oBase, (oThresh * 60) / 100);
                        bool ampOk = (oPeak - ampRef) >= SECOND_RISE_MIN_MM;
                        if (ampOk && (now - oStart) >= SECOND_MIN_ACTIVE_MS && (now - blkLastCount) >= SECOND_COOLDOWN_MS && (oPeak >= MIN_ABS_DEPTH_MM)) {
                            bool entering = mapOriginLeftToEnter(origin == 'L');
                            if (entering) {
                                enterCountRef++;
                                reason = "BLOCK SECOND ENTER";
                            } else {
                                exitCountRef++;
                                reason = "BLOCK SECOND EXIT";
                            }
                            blkLastCount = now;
                        }
                    }
                }
                blkCand = false;
                secondActive = false;
                soloActive = false;
                passActive = false;
                oActive = false;
                st = IDLE;
                lastChange = now;
                if (!reason) reason = "UNBLOCK";
            }
            if (st == BLOCKED) {
                bool bothShallow = (wDepth < (wThresh * 40) / 100) && (originDepth < (oThresh * 40) / 100);
                static const uint32_t FORCE_UNBLOCK_MS = 2000;
                if (bothShallow && (now - blockedSince) >= FORCE_UNBLOCK_MS) {
                    st = IDLE;
                    lastChange = now;
                    reason = "FORCE UNBLOCK";
                    blkCand = false;
                    secondActive = false;
                    soloActive = false;
                    passActive = false;
                    oActive = false;
                }
            }
            wPrevDepth = wDepth;
            break;
        }

        case COOLDOWN:
            // Clear anti-bounce when entering cooldown (successful count)
            lastIncompleteOrigin = 0;
            lastIncompleteUntil = 0;

            // Finalize pending counter only when BOTH sensors are clear
            if (pendingCount && !L && !R) {
                if (pendingEnter) {
                    enterCountRef++;
                    occupancyDeltaRef++;
                } else {
                    exitCountRef++;
                    occupancyDeltaRef--;
                }
                pendingCount = false;
                pendingEnter = false;
            }

            if (now - lastChange >= CDWN_MS) {
                // If still pending after cooldown, cancel it (hesitation)
                if (pendingCount) {
                    pendingCount = false;
                    pendingEnter = false;
                    reason = "COOLDOWN CANCEL";
                }
                st = IDLE;
                lastChange = now;
                if (!reason) reason = "COOLDOWN->IDLE";
            }
            break;
    }
    if (outReason) *outReason = reason;
}


static int computeDefaultThresh(int baseline) {
    int v = (int)(0.22f * baseline);
    v = std::max(150, std::min(300, v));
    return v;
}

// Helper functions for direction mapping
static inline bool mapLRtoEnter(bool ltor, bool leftIsOutside) {
    return (ltor == leftIsOutside);
}
static inline bool mapOriginLeftToEnter(bool originLeft, bool leftIsOutside) {
    return (originLeft == leftIsOutside);
}

// static
bool PeopleCounter::isInvalidRaw_(uint16_t v) {
    return v == 0 || v > 8190 || v == 0xFFFF;
}

static bool waitReady(VL53L1X &sensor, uint16_t timeout_ms) {
    uint32_t start = millis();
    while (!sensor.dataReady()) {
        if (millis() - start > timeout_ms) return false;
        delay(1);
    }
    return true;
}

static void clearInterrupt(VL53L1X &sensor) {
    sensor.writeReg(VL53L1X::SYSTEM__INTERRUPT_CLEAR, 0x01);
}

void PeopleCounter::configureFilters_() {
    leftFilter_.setOffset(0);
    rightFilter_.setOffset(0);
    leftFilter_.setRangeLimits(FILTER_MIN_MM, FILTER_MAX_MM);
    rightFilter_.setRangeLimits(FILTER_MIN_MM, FILTER_MAX_MM);
    leftFilter_.setPublishInterval(FILTER_PUB_MS);
    rightFilter_.setPublishInterval(FILTER_PUB_MS);
    leftFilter_.setAlpha(true, 0.05f, 0.6f);
    rightFilter_.setAlpha(true, 0.05f, 0.6f);
    leftFilter_.setDeadband(true, 5);
    rightFilter_.setDeadband(true, 5);
    leftFilter_.setDeltaNorm(true, 80);
    rightFilter_.setDeltaNorm(true, 80);
    leftFilter_.setStability(false, 10, 1500);
    rightFilter_.setStability(false, 10, 1500);
    leftFilter_.setPercentFilter(false, 0.05f, 1500);
    rightFilter_.setPercentFilter(false, 0.05f, 1500);
}

void PeopleCounter::readSensors_() {
    static uint16_t curPeriodLeftMs = (mountMode_ == MountMode::Side ? SIDE_PERIOD_LEFT_MS : OVERHEAD_PERIOD_LEFT_MS);
    static uint16_t curPeriodRightMs = (mountMode_ == MountMode::Side ? SIDE_PERIOD_RIGHT_MS : OVERHEAD_PERIOD_RIGHT_MS);

    if ((sensorMode_ == 0 || sensorMode_ == 1) && okLeft_ && waitReady(leftToF_, curPeriodLeftMs + 10)) {
        uint16_t v = leftToF_.read();
        clearInterrupt(leftToF_);
        lastLeftMm_ = v;
        lastLeftFiltered_ = leftFilter_.filter((int)v);
        if (!isInvalidRaw_(v)) {
            lastLeftGoodMm_ = v;
        }
    } else if (!(sensorMode_ == 0 || sensorMode_ == 1)) {
        lastLeftMm_ = baselineLeftMm_;
        lastLeftFiltered_ = baselineLeftMm_;
        lastLeftGoodMm_ = baselineLeftMm_;
        presenceLeft_.present = false;
    }

    if ((sensorMode_ == 0 || sensorMode_ == 2) && okRight_ && waitReady(rightToF_, curPeriodRightMs + 10)) {
        uint16_t v = rightToF_.read();
        clearInterrupt(rightToF_);
        lastRightMm_ = v;
        lastRightFiltered_ = rightFilter_.filter((int)v);
        if (!isInvalidRaw_(v)) {
            lastRightGoodMm_ = v;
        }
    } else if (!(sensorMode_ == 0 || sensorMode_ == 2)) {
        lastRightMm_ = baselineRightMm_;
        lastRightFiltered_ = baselineRightMm_;
        lastRightGoodMm_ = baselineRightMm_;
        presenceRight_.present = false;
    }
}

void PeopleCounter::updatePresence_() {
    int threshL = (userThresholdMm_ >= 0 ? userThresholdMm_ : computeDefaultThresh(baselineLeftMm_));
    int threshR = (userThresholdMm_ >= 0 ? userThresholdMm_ : computeDefaultThresh(baselineRightMm_));

    int depthL = baselineLeftMm_ - (int)lastLeftGoodMm_;
    if (depthL < 0) depthL = 0;
    presenceLeft_.lastDepth = depthL;

    int depthR = baselineRightMm_ - (int)lastRightGoodMm_;
    if (depthR < 0) depthR = 0;
    presenceRight_.lastDepth = depthR;

    if (mountMode_ == MountMode::Overhead) {
        if (depthL < OVERHEAD_MIN_HEIGHT_MM) depthL = 0;
        if (depthR < OVERHEAD_MIN_HEIGHT_MM) depthR = 0;
    }

    auto upd = [](Presence& p, int depth, int thresh) {
        if (!p.present) {
            if (depth >= thresh) {
                p.onCount++;
                p.offCount = 0;
                if (p.onCount >= DEBOUNCE_ON_SAMPLES) {
                    p.present = true;
                    p.actMs = millis();
                    p.onCount = 0;
                }
            } else {
                p.onCount = 0;
                p.offCount = 0;
            }
        } else {
            if (depth <= std::max(0, thresh - HYST_MM)) {
                p.offCount++;
                p.onCount = 0;
                if (p.offCount >= DEBOUNCE_OFF_SAMPLES) {
                    p.present = false;
                    p.relMs = millis();
                    p.offCount = 0;
                }
            } else {
                p.offCount = 0;
            }
        }
    };

    upd(presenceLeft_, depthL, threshL);
    upd(presenceRight_, depthR, threshR);
}

void PeopleCounter::applyIdleBaselineAdapt_() {
    uint32_t now = millis();
    if ((now - idleEnteredAt_) >= IDLE_BASELINE_ADAPT_AFTER_MS) {
        if (lastLeftGoodMm_ > 0)
            baselineLeftMm_ = (int)((1.0f - BASELINE_ADAPT_ALPHA) * baselineLeftMm_ + BASELINE_ADAPT_ALPHA * lastLeftGoodMm_);
        if (lastRightGoodMm_ > 0)
            baselineRightMm_ = (int)((1.0f - BASELINE_ADAPT_ALPHA) * baselineRightMm_ + BASELINE_ADAPT_ALPHA * lastRightGoodMm_);
    }
}

void PeopleCounter::sortArray_(uint16_t* arr, size_t n) {
    for (size_t i = 1; i < n; i++) {
        uint16_t key = arr[i];
        size_t j = i;
        while (j > 0 && arr[j - 1] > key) {
            arr[j] = arr[j - 1];
            j--;
        }
        arr[j] = key;
    }
}

uint16_t PeopleCounter::trimmedMedian_(uint16_t* arr, size_t n) {
    size_t trim = n / 10;
    size_t start = trim;
    size_t end = n - trim;
    if (end <= start) return arr[n / 2];
    size_t count = end - start;
    return arr[start + count / 2];
}

void PeopleCounter::savePrefs_() {
    prefs_.begin(config_.prefsNamespace, false);
    prefs_.putUChar("mode", (uint8_t)mountMode_);
    prefs_.putInt("baseL", baselineLeftMm_);
    prefs_.putInt("baseR", baselineRightMm_);
    prefs_.putInt("thresh", userThresholdMm_);
    prefs_.putBool("leftOut", leftIsOutside_);
    prefs_.putUChar("sensorMode", sensorMode_);
    prefs_.end();
    Serial.println(F("Preferences saved"));
}

void PeopleCounter::loadPrefs_() {
    prefs_.begin(config_.prefsNamespace, true);
    if (prefs_.isKey("mode"))
        mountMode_ = (MountMode)prefs_.getUChar("mode", (uint8_t)mountMode_);
    if (prefs_.isKey("baseL"))
        baselineLeftMm_ = prefs_.getInt("baseL", baselineLeftMm_);
    if (prefs_.isKey("baseR"))
        baselineRightMm_ = prefs_.getInt("baseR", baselineRightMm_);
    if (prefs_.isKey("thresh"))
        userThresholdMm_ = prefs_.getInt("thresh", userThresholdMm_);
    if (prefs_.isKey("leftOut"))
        leftIsOutside_ = prefs_.getBool("leftOut", leftIsOutside_);
    if (prefs_.isKey("sensorMode"))
        sensorMode_ = prefs_.getUChar("sensorMode", sensorMode_);
    prefs_.end();
    Serial.println(F("Preferences loaded"));
}

void PeopleCounter::resetPrefsInternal_() {
    prefs_.begin(config_.prefsNamespace, false);
    prefs_.clear();
    prefs_.end();
    Serial.println(F("Preferences reset"));
}

void PeopleCounter::printStatus_(const char* reason) {
    String line;
    line.reserve(96);
    line += F("t=");
    line += String(millis());
    line += F(", L=");
    line += String(lastLeftGoodMm_);
    line += F("mm");
    line += F(", R=");
    line += String(lastRightGoodMm_);
    line += F("mm");
    line += F(", state=");
    // state name would require FSM access - simplified for now
    line += F(", ENTER=");
    line += String(enterCount_);
    line += F(", EXIT=");
    line += String(exitCount_);
    if (reason) {
        line += F(", reason=");
        line += reason;
    }
    // Only print to Serial if enabled; always log to file.
    if (serialStatusEnabled_) {
        Serial.println(line);
    }
    if (logFile_) {
        logFile_.println(line);
        uint32_t now = millis();
        if (now - lastFlushMs_ > 1000) {
            lastFlushMs_ = now;
            logFile_.flush();
        }
    }
}

bool PeopleCounter::initTOFPair_() {
    pinMode(config_.xshutLeftPin, OUTPUT);
    pinMode(config_.xshutRightPin, OUTPUT);
    digitalWrite(config_.xshutLeftPin, LOW);
    digitalWrite(config_.xshutRightPin, LOW);
    delay(10);

    if (sensorMode_ == 0 || sensorMode_ == 1) {
        digitalWrite(config_.xshutLeftPin, HIGH);
        delay(50);
        leftToF_.setTimeout(500);
        if (!leftToF_.init()) {
            okLeft_ = false;
            Serial.println(F("Left ToF init failed"));
        } else {
            okLeft_ = true;
            leftToF_.setAddress(ADDR_LEFT);
        }
    } else {
        okLeft_ = false;
    }

    if (sensorMode_ == 0 || sensorMode_ == 2) {
        digitalWrite(config_.xshutRightPin, HIGH);
        delay(50);
        rightToF_.setTimeout(500);
        if (!rightToF_.init()) {
            okRight_ = false;
            Serial.println(F("Right ToF init failed"));
        } else {
            okRight_ = true;
            rightToF_.setAddress(ADDR_RIGHT);
        }
    } else {
        okRight_ = false;
    }

    if (!okLeft_ && !okRight_) return false;

    VL53L1X::DistanceMode dm = VL53L1X::Short;
    uint32_t budgetUs;
    uint16_t perL, perR;

    if (mountMode_ == MountMode::Side) {
        budgetUs = SIDE_BUDGET_US;
        perL = SIDE_PERIOD_LEFT_MS;
        perR = SIDE_PERIOD_RIGHT_MS;
    } else {
        budgetUs = OVERHEAD_BUDGET_US;
        perL = OVERHEAD_PERIOD_LEFT_MS;
        perR = OVERHEAD_PERIOD_RIGHT_MS;
    }

    if (okLeft_) {
        leftToF_.setDistanceMode(dm);
        leftToF_.setMeasurementTimingBudget(budgetUs);
        leftToF_.startContinuous(perL);
    }
    if (okRight_) {
        rightToF_.setDistanceMode(dm);
        rightToF_.setMeasurementTimingBudget(budgetUs);
        rightToF_.startContinuous(perR);
    }

    Serial.print(F("Sensors initialized: budgetUs="));
    Serial.print(budgetUs);
    Serial.print(F(", periods="));
    Serial.print(perL);
    Serial.print(F("/"));
    Serial.println(perR);

    lastLeftGoodMm_ = baselineLeftMm_;
    lastRightGoodMm_ = baselineRightMm_;
    return true;
}

void PeopleCounter::reinitSensorsFromMode_() {
    if (!okLeft_ && !okRight_) {
        Serial.println(F("Reinit skipped: no sensors OK"));
        return;
    }

    if (okLeft_) leftToF_.stopContinuous();
    if (okRight_) rightToF_.stopContinuous();
    delay(5);

    VL53L1X::DistanceMode dm = VL53L1X::Short;
    uint32_t budgetUs;
    uint16_t perL, perR;

    if (mountMode_ == MountMode::Side) {
        budgetUs = SIDE_BUDGET_US;
        perL = SIDE_PERIOD_LEFT_MS;
        perR = SIDE_PERIOD_RIGHT_MS;
    } else {
        budgetUs = OVERHEAD_BUDGET_US;
        perL = OVERHEAD_PERIOD_LEFT_MS;
        perR = OVERHEAD_PERIOD_RIGHT_MS;
    }

    if (okLeft_) {
        leftToF_.setDistanceMode(dm);
        leftToF_.setMeasurementTimingBudget(budgetUs);
        leftToF_.startContinuous(perL);
    }
    if (okRight_) {
        rightToF_.setDistanceMode(dm);
        rightToF_.setMeasurementTimingBudget(budgetUs);
        rightToF_.startContinuous(perR);
    }

    Serial.print(F("Sensors reinitialized: mode="));
    Serial.print(mountMode_ == MountMode::Side ? "SIDE" : "OVERHEAD");
    Serial.print(F(", budgetUs="));
    Serial.print(budgetUs);
    Serial.print(F(", periods="));
    Serial.print(perL);
    Serial.print(F("/"));
    Serial.println(perR);
}

void PeopleCounter::startCalibrationSeconds_(uint16_t seconds, bool saveAfter, bool requireClear) {
    if (seconds < 5) seconds = 5;
    if (seconds > 30) seconds = 30;

    Serial.print(F("Calibration: "));
    Serial.print(seconds);
    Serial.println(F("s baseline acquisition"));

    uint32_t endMs = millis() + (uint32_t)seconds * 1000UL;
    size_t nL = 0, nR = 0;
    uint32_t lastPrint = 0;

    while ((int32_t)(millis() - (int32_t)endMs) < 0) {
        readSensors_();
        updatePresence_();

        if (!requireClear || (!presenceLeft_.present && !presenceRight_.present)) {
            if (nL < CalBufMax && lastLeftGoodMm_ > 0)
                calBufLeft_[nL++] = lastLeftGoodMm_;
            if (nR < CalBufMax && lastRightGoodMm_ > 0)
                calBufRight_[nR++] = lastRightGoodMm_;
        }

        if (millis() - lastPrint >= 1000) {
            lastPrint = millis();
            Serial.print(F("Remaining: "));
            Serial.print((endMs > millis() ? endMs - millis() : 0) / 1000);
            Serial.println(F(" s"));
        }
        delay(5);
    }

    if (nL < 5 || nR < 5) {
        Serial.println(F("Calibration failed: insufficient samples"));
        return;
    }

    sortArray_(calBufLeft_, nL);
    sortArray_(calBufRight_, nR);
    baselineLeftMm_ = trimmedMedian_(calBufLeft_, nL);
    baselineRightMm_ = trimmedMedian_(calBufRight_, nR);

    Serial.print(F("Baselines L/R set: "));
    Serial.print(baselineLeftMm_);
    Serial.print(F(" / "));
    Serial.println(baselineRightMm_);

    idleEnteredAt_ = millis();
    if (saveAfter) {
        savePrefs_();
    }
}

PeopleCounter::Result PeopleCounter::begin(const Config& cfg) {
    config_ = cfg;
    mountMode_ = cfg.leftIsOutside ? MountMode::Side : MountMode::Side; // default; real mode loaded from prefs
    sensorMode_ = cfg.sensorMode;
    leftIsOutside_ = cfg.leftIsOutside;

    Wire.begin(cfg.sdaPin, cfg.sclPin);
    Wire.setClock(400000);

    if (!SPIFFS.begin(true)) {
        return Result::FileError;
    }

    SPIFFS.remove(cfg.logPath);
    logFile_ = SPIFFS.open(cfg.logPath, FILE_WRITE);
    if (!logFile_) {
        return Result::FileError;
    }
    logFile_.println(F("Session start"));
    logFile_.flush();

    loadPrefs_();

    if (!initTOFPair_()) {
        return Result::SensorError;
    }

    configureFilters_();
    idleEnteredAt_ = millis();

    // initialize last good to baselines after loading prefs
    lastLeftGoodMm_ = baselineLeftMm_;
    lastRightGoodMm_ = baselineRightMm_;

    return Result::Ok;
}

void PeopleCounter::loop() {
    // NOTE: serial command handling is intentionally left outside the class to keep
    // this library logic-focused; the application can implement its own command
    // interface using the public API.

    readSensors_();
    updatePresence_();

    const char* reason = nullptr;
    static DoorCounterFSM fsm; // internal FSM instance

    int threshL = (userThresholdMm_ >= 0 ? userThresholdMm_ : computeDefaultThresh(baselineLeftMm_));
    int threshR = (userThresholdMm_ >= 0 ? userThresholdMm_ : computeDefaultThresh(baselineRightMm_));

    int32_t localDelta = 0;
    const char* reasonPtr = nullptr;
    fsm.tick(presenceLeft_.present,
             presenceRight_.present,
             millis(),
             presenceLeft_.lastDepth,
             presenceRight_.lastDepth,
             threshL,
             threshR,
             presenceLeft_.actMs,
             presenceRight_.actMs,
             presenceLeft_.relMs,
             presenceRight_.relMs,
             &reasonPtr,
             leftIsOutside_,
             enterCount_,
             exitCount_,
             localDelta);

    reason = reasonPtr;

    if (localDelta != 0) {
        occupancy_ += localDelta;
        occupancyDelta_ += localDelta;
        occupancyDeltaSinceReset_ += localDelta;
        if (debugEnabled_) {
            Serial.printf("PeopleCounter event: delta=%ld, occupancy=%ld, reason=%s\n",
                         (long)localDelta,
                         (long)occupancy_,
                         reason ? reason : "(none)");
        }
    }


    if (fsm.state() == DoorCounterFSM::IDLE) {
        static bool wasIdle = false;
        if (!wasIdle) {
            idleEnteredAt_ = millis();
            wasIdle = true;
        }
    } else {
        static bool wasIdle = true;
        wasIdle = false;
    }

    if (fsm.state() != DoorCounterFSM::BLOCKED) {
        applyIdleBaselineAdapt_();
    }

    // Config auto-calibration logic
    if (cfgArmed_) {
        if (!presenceLeft_.present && !presenceRight_.present) {
            if (cfgClearStarted_ == 0) cfgClearStarted_ = millis();
            if ((int32_t)(millis() - (int32_t)(cfgClearStarted_ + cfgClearWindowMs_)) >= 0) {
                startCalibrationSeconds_(cfgSeconds_, true, true);
                cfgArmed_ = false;
                cfgClearStarted_ = 0;
            }
        } else {
            cfgClearStarted_ = 0;
        }
    }

    // Always build the status line for logs, but Serial print is disabled by default.
    printStatus_(reason);
}

void PeopleCounter::resetCounters() {
    enterCount_ = 0;
    exitCount_ = 0;
    occupancyDelta_ = 0;
    occupancy_ = 0;
}

uint32_t PeopleCounter::enterCount() const { return enterCount_; }

uint32_t PeopleCounter::exitCount() const { return exitCount_; }

int32_t PeopleCounter::consumeDelta() {
    int32_t delta = (int32_t)enterCount_ - (int32_t)exitCount_;
    enterCount_ = 0;
    exitCount_ = 0;
    occupancy_ += delta;
    occupancyDelta_ = 0;
    return delta;
}

void PeopleCounter::setMountMode(MountMode mode) {
    mountMode_ = mode;
    reinitSensorsFromMode_();
}

PeopleCounter::MountMode PeopleCounter::mountMode() const { return mountMode_; }

void PeopleCounter::setSensorMode(uint8_t mode) {
    sensorMode_ = mode;
    // full re-init of sensors according to new mode
    reinitSensorsFromMode_();
}

uint8_t PeopleCounter::sensorMode() const { return sensorMode_; }

void PeopleCounter::setLeftOutside(bool leftOutside) {
    leftIsOutside_ = leftOutside;
}

bool PeopleCounter::leftOutside() const { return leftIsOutside_; }

void PeopleCounter::setUserThreshold(int thresholdMm) {
    userThresholdMm_ = thresholdMm;
}

int PeopleCounter::userThreshold() const { return userThresholdMm_; }

void PeopleCounter::savePreferences() { savePrefs_(); }

void PeopleCounter::loadPreferences() { loadPrefs_(); }

void PeopleCounter::resetPreferences() {
    resetPrefsInternal_();
}

void PeopleCounter::startCalibration(uint16_t seconds, bool saveAfter, bool requireClear) {
    startCalibrationSeconds_(seconds, saveAfter, requireClear);
}

int32_t PeopleCounter::getOccupancyDelta() {
    int32_t delta = occupancyDelta_;
    occupancyDelta_ = 0;
    return delta;
}

void PeopleCounter::handleEnterEvent(const char* reason) {
    enterCount_++;
    occupancy_++;
    occupancyDelta_++;
    occupancyDeltaSinceReset_++;

    if (debugEnabled_) {
        Serial.printf("[PeopleCounter] ENTER, occupancy=%ld, reason=%s\n",
                      static_cast<long>(occupancy_),
                      (reason && *reason) ? reason : "unknown");
    }
}

void PeopleCounter::handleExitEvent(const char* reason) {
    exitCount_++;
    occupancy_--;
    occupancyDelta_--;
    occupancyDeltaSinceReset_--;

    if (debugEnabled_) {
        Serial.printf("[PeopleCounter] EXIT, occupancy=%ld, reason=%s\n",
                      static_cast<long>(occupancy_),
                      (reason && *reason) ? reason : "unknown");
    }
}

} // namespace people_counter
