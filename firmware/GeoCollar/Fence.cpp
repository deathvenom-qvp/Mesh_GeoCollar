// SPDX-License-Identifier: GPL-3.0-or-later

#include "Fence.h"

#include <cstdio>
#include <cstring>

#include <cmath>

namespace geocollar
{

namespace
{
constexpr double kEarthRadiusM = 6371008.8;
constexpr double kDegToRad = 3.14159265358979323846 / 180.0;
constexpr double kIntToDeg = 1e-7;

struct Vec {
    double x;
    double y;
};

/// Equirectangular projection around a reference point, in metres.
Vec project(int32_t latI, int32_t lonI, int32_t refLatI, int32_t refLonI, double cosRef)
{
    const double dLat = (static_cast<double>(latI) - refLatI) * kIntToDeg * kDegToRad;
    const double dLon = (static_cast<double>(lonI) - refLonI) * kIntToDeg * kDegToRad;
    return {dLon * cosRef * kEarthRadiusM, dLat * kEarthRadiusM};
}

double distToSegment(Vec p, Vec a, Vec b)
{
    const double vx = b.x - a.x, vy = b.y - a.y;
    const double wx = p.x - a.x, wy = p.y - a.y;
    const double len2 = vx * vx + vy * vy;
    double t = len2 > 0 ? (wx * vx + wy * vy) / len2 : 0;
    if (t < 0)
        t = 0;
    else if (t > 1)
        t = 1;
    const double dx = p.x - (a.x + t * vx), dy = p.y - (a.y + t * vy);
    return std::sqrt(dx * dx + dy * dy);
}
} // namespace

float signedDistanceM(const Zone &zone, int32_t latI, int32_t lonI)
{
    const size_t n = zone.vertexCount;
    if (n < 3)
        return 1e9f; // a degenerate zone constrains nothing

    const int32_t refLat = zone.latI[0], refLon = zone.lonI[0];
    const double cosRef = std::cos(refLat * kIntToDeg * kDegToRad);
    const Vec p = project(latI, lonI, refLat, refLon, cosRef);

    bool inside = false;
    double best = 1e18;
    Vec prev = project(zone.latI[n - 1], zone.lonI[n - 1], refLat, refLon, cosRef);
    for (size_t i = 0; i < n; i++) {
        const Vec cur = project(zone.latI[i], zone.lonI[i], refLat, refLon, cosRef);
        // Ray casting for inside/outside.
        if ((cur.y > p.y) != (prev.y > p.y)) {
            const double xCross = prev.x + (p.y - prev.y) * (cur.x - prev.x) / (cur.y - prev.y);
            if (p.x < xCross)
                inside = !inside;
        }
        const double d = distToSegment(p, prev, cur);
        if (d < best)
            best = d;
        prev = cur;
    }

    const bool allowed = (zone.kind == ZoneKind::KeepIn) ? inside : !inside;
    return static_cast<float>(allowed ? best : -best);
}

float clearanceM(const FenceSet &fences, int32_t latI, int32_t lonI)
{
    float best = 1e9f;
    for (size_t i = 0; i < fences.zoneCount && i < kMaxZones; i++) {
        const float d = signedDistanceM(fences.zones[i], latI, lonI);
        if (d < best)
            best = d;
    }
    return best;
}

uint16_t alertWidthM(const FenceSet &fences)
{
    uint16_t m = 0;
    for (size_t i = 0; i < fences.zoneCount && i < kMaxZones; i++) {
        const uint16_t w = bandWidthM(fences.zones[i]);
        if (w > m)
            m = w;
    }
    return m;
}

Band bandFor(const Zone &z, float d)
{
    if (d < 0)
        return Band::Outside;
    if (d < z.dangerM)
        return Band::Danger;
    if (d < (float)z.dangerM + z.warningM)
        return Band::Warning;
    if (d < (float)bandWidthM(z))
        return Band::Attention;
    return Band::Clear;
}

bool sameFences(const FenceSet &a, const FenceSet &b)
{
    if (a.zoneCount != b.zoneCount || a.beepPulseS != b.beepPulseS || a.vibratePulseS != b.vibratePulseS)
        return false;
    for (size_t i = 0; i < a.zoneCount && i < kMaxZones; i++) {
        const Zone &x = a.zones[i];
        const Zone &y = b.zones[i];
        if (x.kind != y.kind || x.dangerM != y.dangerM || x.warningM != y.warningM || x.attentionM != y.attentionM ||
            x.vertexCount != y.vertexCount)
            return false;
        for (size_t v = 0; v < x.vertexCount && v < kMaxVertices; v++)
            if (x.latI[v] != y.latI[v] || x.lonI[v] != y.lonI[v])
                return false;
    }
    return true;
}

bool setGpsInsideSecs(Settings &s, uint8_t secs)
{
    const uint16_t v = secs ? secs : 1; // 1 s: Meshtastic keeps the GPS on and reports every second
    if (s.gpsFastSecs == v)
        return false;
    s.gpsFastSecs = v;
    return true;
}

void sanitizeSettings(Settings &s)
{
    const Settings d; // the defaults, for values that make no sense at all
    if (s.maxShockLevel > 99)
        s.maxShockLevel = 99;
    if (s.shockLevel > s.maxShockLevel)
        s.shockLevel = s.maxShockLevel;
    if (s.vibrateLevel > 99)
        s.vibrateLevel = 99;
    if (s.maxShocksPerHour > kShockHistory)
        s.maxShocksPerHour = kShockHistory; // the hourly limit cannot count further than its history
    if (s.lostConfirmFixes == 0)
        s.lostConfirmFixes = d.lostConfirmFixes;
    if (s.rearmFixes == 0)
        s.rearmFixes = d.rearmFixes;
    if (s.correctionMs == 0)
        s.correctionMs = d.correctionMs;
    if (s.gpsFastSecs == 0)
        s.gpsFastSecs = d.gpsFastSecs;
    if (s.gpsSlowSecs < s.gpsFastSecs)
        s.gpsSlowSecs = s.gpsFastSecs;
    if (s.gpsLostSecs == 0)
        s.gpsLostSecs = d.gpsLostSecs;
    if (s.dogSpeedMps == 0)
        s.dogSpeedMps = d.dogSpeedMps;
    s.minSats = kMinFixSats; // fixed; state files from before 0.19.11 hold 5
}

// ---------------------------------------------------------------------------------------------

void FenceEngine::setFences(const FenceSet &fences)
{
    // A dog that is past a line, or lost, stays so under new fences: the owner may well be
    // redrawing them because the dog is out. Starting afresh would correct it on its way back in
    // (or forget that it is lost) as soon as one fix put it in a band of the new lines. It is
    // let go only as usual: clear of every band (lost: for rearmFixes fixes in a row).
    const CollarState was = state_;
    const bool out = fences.zoneCount && (was == CollarState::Outside || was == CollarState::Lost);
    fences_ = fences;
    rearmCount_ = 0;
    resetSecondLook();
    if (out) {
        quiet_ = true;
        state_ = was; // outsideCount_ and the shocks of this breach carry on too
        return;
    }
    outsideCount_ = 0;
    shocksThisBreach_ = 0;
    quiet_ = false;
    located_ = false;
    state_ = fences_.zoneCount ? CollarState::Inside : CollarState::NoFence;
}

void FenceEngine::forceLost()
{
    state_ = CollarState::Lost;
    rearmCount_ = 0;
    resetSecondLook();
}

void FenceEngine::clearLost()
{
    if (state_ == CollarState::Lost)
        state_ = fences_.zoneCount ? CollarState::Inside : CollarState::NoFence;
    outsideCount_ = 0;
    rearmCount_ = 0;
    shocksThisBreach_ = 0;
    quiet_ = false;
    located_ = false;
    resetSecondLook();
}

bool FenceEngine::fixIsGood(const Fix &fix) const
{
    if (fix.latI == 0 && fix.lonI == 0)
        return false;
    if (fix.pdopX100 != 0 && fix.pdopX100 > settings_.maxPdopX100)
        return false;
    if (fix.sats < settings_.minSats)
        return false; // too few satellites, or a count the GPS did not give

    return true;
}

bool FenceEngine::shockAllowed(uint32_t nowMs)
{
    if (!settings_.shockEnabled || shocksThisBreach_ >= settings_.maxShocksPerBreach)
        return false;
    size_t inLastHour = 0;
    for (size_t i = 0; i < shockCount_; i++) {
        if (nowMs - shockTimes_[i] < 3600000u)
            inLastHour++;
    }
    return inLastHour < settings_.maxShocksPerHour;
}

void FenceEngine::setState(CollarState s, Decision &d)
{
    if (s != state_) {
        state_ = s;
        d.sendStatus = true;
    }
}

void FenceEngine::resetSecondLook()
{
    agreed_ = Band::Clear;
    verifying_ = false;
}

void FenceEngine::secondLook(Band band, uint32_t nowMs)
{
    if (band <= agreed_) {
        // No deeper than the readings have agreed on already, so there is nothing to wait for.
        // A milder band counts at once: going deeper again is then checked again.
        agreed_ = band;
        verifying_ = false;
        return;
    }
    const uint32_t waited = nowMs - verifyMs_;
    if (!verifying_ || waited > kVerifyStaleMs) {
        // The first reading this deep: wait, then look again.
        verifying_ = true;
        verifyMs_ = nowMs;
        verifyBand_ = band;
        return;
    }
    if (band < verifyBand_)
        verifyBand_ = band; // what all the readings since the first agree on
    if (waited < kVerifyMs)
        return; // too soon after the first to count as a second look
    agreed_ = verifyBand_;
    verifying_ = band > agreed_;
    if (verifying_) {
        // Deeper still than what was agreed: that takes a second look of its own.
        verifyMs_ = nowMs;
        verifyBand_ = band;
    }
}

Decision FenceEngine::onFix(const Fix &fix)
{
    Decision d = evaluate(fix);
    if (verifying_ && !quiet_ && settings_.correctionsEnabled && state_ == CollarState::Warning) {
        d.verify = true;
        d.verifyAtMs = verifyMs_ + kVerifyMs;
    }
    return d;
}

Decision FenceEngine::evaluate(const Fix &fix)
{
    Decision d;
    if (state_ == CollarState::NoFence)
        return d;
    if (!fixIsGood(fix)) {
        d.fixRejected = true;
        return d;
    }

    // Every zone has its own bands; the most severe band over all zones decides.
    float c = 1e9f;
    Band band = Band::Clear;
    for (size_t i = 0; i < fences_.zoneCount && i < kMaxZones; i++) {
        const Zone &z = fences_.zones[i];
        const float zd = signedDistanceM(z, fix.latI, fix.lonI);
        if (zd < c)
            c = zd;
        const Band b = bandFor(z, zd);
        if (b > band)
            band = b;
    }
    d.clearanceM = c;
    located_ = true;

    // Lost: never correct; just watch for the dog coming all the way back in.
    if (state_ == CollarState::Lost) {
        if (band == Band::Clear) {
            if (++rearmCount_ >= settings_.rearmFixes) {
                rearmCount_ = 0;
                outsideCount_ = 0;
                shocksThisBreach_ = 0;
                quiet_ = false;
                setState(CollarState::Inside, d);
            }
        } else {
            rearmCount_ = 0;
        }
        return d;
    }

    if (band == Band::Outside) {
        // Past the line: stop correcting at once. Correcting a dog that is out (or on its way
        // back) teaches the wrong thing. Stay quiet until it is clear of every band again.
        quiet_ = true;
        resetSecondLook();
        outsideCount_++;
        if (outsideCount_ >= settings_.lostConfirmFixes) {
            setState(CollarState::Lost, d);
            d.sendBreach = true;
            return d;
        }
        setState(CollarState::Outside, d);
        return d;
    }

    outsideCount_ = 0;
    if (band == Band::Clear) {
        shocksThisBreach_ = 0;
        quiet_ = false;
        resetSecondLook();
        setState(CollarState::Inside, d);
        return d;
    }

    // Inside, in a band: beep, then vibrate, then (danger band) shock, each only for a band that
    // a second look has agreed on. Silent while coming back in after being past the line.
    setState(CollarState::Warning, d);
    secondLook(band, fix.nowMs); // also with corrections off, so that it is up to date when they come back on
    if (quiet_ || !settings_.correctionsEnabled)
        return d;
    switch (agreed_) {
    case Band::Attention:
        d.correction = Correction::Beep;
        break;
    case Band::Warning:
        d.correction = Correction::Vibrate;
        d.intensity = settings_.vibrateLevel;
        break;
    case Band::Danger: // only a zone with a danger band has one
        correctHard(d, fix.nowMs);
        break;
    default: // nothing agreed yet: the first reading in a band
        break;
    }
    return d;
}

uint8_t FenceEngine::manualShock(uint8_t level, uint32_t nowMs, bool atHome)
{
    if (level == 0 || !settings_.correctionsEnabled || (state_ != CollarState::Inside && state_ != CollarState::Warning))
        return 0; // corrections stop entirely once the dog is past the line
    if (!located_ && !atHome)
        return 0; // inside only by default, e.g. after a restart while the dog was out
    Decision d;
    correctHard(d, nowMs); // counts the shock when it is allowed
    if (d.correction != Correction::Shock)
        return 0;
    return level < settings_.maxShockLevel ? level : settings_.maxShockLevel;
}

void FenceEngine::correctHard(Decision &d, uint32_t nowMs)
{
    if (shockAllowed(nowMs)) {
        d.correction = Correction::Shock;
        d.intensity = settings_.shockLevel < settings_.maxShockLevel ? settings_.shockLevel : settings_.maxShockLevel;
        shocksThisBreach_++;
        shockTimes_[shockHead_] = nowMs;
        shockHead_ = (shockHead_ + 1) % kShockHistory;
        if (shockCount_ < kShockHistory)
            shockCount_++;
    } else {
        d.correction = Correction::Vibrate;
        d.intensity = settings_.vibrateLevel;
    }
}

uint32_t gpsIntervalSecs(const Settings &s, CollarState state, float clearanceM, uint16_t alertWidthM, bool beacon,
                         bool relayed, bool sameEverywhere)
{
    if (!s.gpsPacing || state == CollarState::NoFence)
        return 0;
    const uint32_t fast = s.gpsFastSecs ? s.gpsFastSecs : 1;
    // A lost dog: a fix only while something can pass it on, and then once a minute.
    if (beacon || state == CollarState::Lost)
        return relayed ? kLostGpsSecs : kLostOffGpsSecs;
    switch (state) {
    case CollarState::Warning:
        return fast;
    case CollarState::Outside:
        return fast < kOutsideGpsSecs ? fast : kOutsideGpsSecs;
    default:
        break;
    }
    // Within kNearAlertM of the outermost band, every gpsFastSecs; from there to kMidAlertM, slower
    // in step with the distance, up to kMidGpsSecs; further in, every kFarGpsSecs.
    const float room = clearanceM - (float)alertWidthM;
    if (sameEverywhere || !(room > kNearAlertM))
        return fast;
    if (room > kMidAlertM)
        return fast > kFarGpsSecs ? fast : kFarGpsSecs;
    if (fast >= kMidGpsSecs)
        return fast;
    return fast + (uint32_t)((room - kNearAlertM) * (float)(kMidGpsSecs - fast) / (kMidAlertM - kNearAlertM));
}

void BaseLink::onSent(uint32_t nowMs)
{
    if (unanswered_ == 0)
        firstUnansweredMs_ = nowMs;
    if (unanswered_ < UINT8_MAX)
        unanswered_++;
}

void BaseLink::onHeard()
{
    heard_ = true;
    unanswered_ = 0;
    if (!reachable_) {
        reachable_ = true;
        changed_ = true;
    }
}

bool BaseLink::tick(uint32_t nowMs)
{
    if (reachable_ && unanswered_ >= kMissLimit && nowMs - firstUnansweredMs_ >= kSilentMs) {
        reachable_ = false;
        changed_ = true;
    }
    const bool changed = changed_;
    changed_ = false;
    return changed;
}

uint32_t reportIntervalMs(uint32_t normalMs, uint32_t lostMs, bool lost, bool baseReachable)
{
    if (!lost)
        return normalMs;
    if (!baseReachable)
        return kLostProbeMs;
    return normalMs > lostMs ? lostMs : normalMs;
}

uint32_t fixOverdueMs(uint32_t gpsIntervalSecs)
{
    uint32_t secs = gpsIntervalSecs ? gpsIntervalSecs : 120;
    if (secs <= 10)
        return 45 * 1000;
    if (secs > 3600)
        secs = 3600;
    return (secs + 60) * 1000;
}

uint32_t gpsSettingSecs(uint32_t fixEverySecs)
{
    constexpr uint32_t kAlwaysOnSecs = 10, kMaxHoldSecs = 20;
    if (fixEverySecs <= kAlwaysOnSecs)
        return fixEverySecs;
    if (fixEverySecs >= 2 * kMaxHoldSecs + kAlwaysOnSecs)
        return fixEverySecs - kMaxHoldSecs; // a hold of the full 20 s
    // interval + (interval - 10) = fixEverySecs, rounded down so the fixes come a little early
    return (fixEverySecs + kAlwaysOnSecs) / 2;
}

bool FixWatch::tick(uint32_t nowMs, uint32_t gpsIntervalSecs)
{
    if (!started_ || gpsIntervalSecs != intervalSecs_) {
        started_ = true;
        intervalSecs_ = gpsIntervalSecs;
        paceMs_ = nowMs;
        paceFresh_ = true;
    }
    if (noFix_)
        return true; // until the next fix
    const uint32_t overdue = fixOverdueMs(intervalSecs_);
    uint32_t age = nowMs - fixMs_;
    if (paceFresh_) {
        const uint32_t sincePace = nowMs - paceMs_;
        if (sincePace > overdue)
            paceFresh_ = false; // a flag, so the allowance does not come back when the clock wraps
        else if (sincePace < age)
            age = sincePace;
    }
    if (age > overdue)
        noFix_ = true;
    return noFix_;
}

// ---------------------------------------------------------------------------------------------

bool CorrectionPulser::onDecision(const Decision &d, const FenceSet &f, uint32_t nowMs)
{
    fixMs_ = nowMs;
    const bool repeatable = d.correction == Correction::Beep || d.correction == Correction::Vibrate;
    if (!repeatable) {
        // Shock is never repeated between fixes, and None ends any pulsing.
        current_ = Correction::None;
        return d.correction != Correction::None;
    }
    const uint8_t period = periodFor(d.correction, f);
    const bool changed = d.correction != current_;
    current_ = d.correction;
    intensity_ = d.intensity;
    if (period == 0 || changed || nowMs - lastMs_ >= period * 1000u) {
        lastMs_ = nowMs;
        return true;
    }
    return false; // a pulse went out recently; the next one is on the pulse timer
}

Correction CorrectionPulser::poll(const FenceSet &f, uint32_t nowMs, bool allowed, uint8_t &intensity)
{
    if (current_ == Correction::None)
        return Correction::None;
    if (!allowed || nowMs - fixMs_ > kStaleMs) {
        current_ = Correction::None; // corrections switched off, or no fresh fix: stop pulsing
        return Correction::None;
    }
    const uint8_t period = periodFor(current_, f);
    if (period == 0 || nowMs - lastMs_ < period * 1000u)
        return Correction::None;
    lastMs_ = nowMs;
    intensity = intensity_;
    return current_;
}

uint8_t CorrectionPulser::periodFor(Correction c, const FenceSet &f)
{
    return c == Correction::Beep ? f.beepPulseS : c == Correction::Vibrate ? f.vibratePulseS : 0;
}

// ---------------------------------------------------------------------------------------------

void LostBeacon::onFix(bool outside, uint32_t nowMs)
{
    if (!outside) {
        // Back inside: everything stops, and a silenced beacon is armed again for next time.
        outside_ = active_ = silenced_ = false;
        return;
    }
    if (!outside_) {
        outside_ = true;
        outsideSinceMs_ = nowMs;
    }
    tick(nowMs);
}

void LostBeacon::tick(uint32_t nowMs)
{
    if (outside_ && !active_ && !silenced_ && nowMs - outsideSinceMs_ >= kTriggerMs) {
        active_ = true;
        activeSinceMs_ = nowMs;
        meshSent_ = false;
    }
}

void LostBeacon::silence()
{
    if (outside_)
        silenced_ = true;
    active_ = false;
}

void LostBeacon::reset()
{
    outside_ = active_ = silenced_ = meshSent_ = false;
}

bool LostBeacon::bleOn(uint32_t nowMs) const
{
    return active_ && (nowMs - activeSinceMs_) % (kBleOnMs + kBleOffMs) < kBleOnMs;
}

bool LostBeacon::meshDue(uint32_t nowMs)
{
    if (!active_ || (meshSent_ && nowMs - lastMeshMs_ < kMeshEveryMs))
        return false;
    meshSent_ = true;
    lastMeshMs_ = nowMs;
    return true;
}

namespace
{
/// Phone number without spaces, dots or brackets, to save room in a Bluetooth name.
void compactPhone(const char *in, char *out, size_t cap)
{
    size_t n = 0;
    for (; *in && n + 1 < cap; in++)
        if (*in != ' ' && *in != '.' && *in != '(' && *in != ')')
            out[n++] = *in;
    out[n] = '\0';
}

/// Cut a UTF-8 string to at most max bytes without splitting a character.
size_t utf8Cut(const char *s, size_t max)
{
    size_t n = strlen(s);
    if (n <= max)
        return n;
    n = max;
    while (n > 0 && (static_cast<uint8_t>(s[n]) & 0xC0) == 0x80)
        n--;
    return n;
}
} // namespace

size_t beaconName(const char *dog, const char *phone, char *out, size_t cap)
{
    if (!cap)
        return 0;
    char ph[32];
    compactPhone(phone ? phone : "", ph, sizeof(ph));
    const char *d = (dog && *dog) ? dog : "Dog";
    const size_t max = cap - 1;
    const size_t phLen = strlen(ph);
    const char *mid = phLen ? " is lost " : " is lost";
    // Full form, then without "is", then with the dog's name cut short.
    size_t need = strlen(d) + strlen(mid) + phLen;
    if (need > max && phLen)
        mid = " lost ";
    const size_t fixed = strlen(mid) + phLen;
    size_t dogLen = fixed < max ? utf8Cut(d, max - fixed) : 0;
    int n = snprintf(out, cap, "%.*s%s%s", (int)dogLen, d, mid, ph);
    if (n < 0)
        return 0;
    return (size_t)n < cap ? (size_t)n : cap - 1;
}

size_t beaconText(const char *dog, const char *owner, const char *phone, int32_t latI, int32_t lonI, char *out, size_t cap)
{
    const char *d = (dog && *dog) ? dog : "this dog";
    int n;
    if (phone && *phone)
        n = snprintf(out, cap, "Please help get %s home. Call %s%s%s.", d, owner && *owner ? owner : "", owner && *owner ? " " : "", phone);
    else
        n = snprintf(out, cap, "Please help get %s home.", d);
    if (n > 0 && (size_t)n < cap && (latI || lonI)) {
        const int32_t la = latI < 0 ? -latI : latI, lo = lonI < 0 ? -lonI : lonI;
        n += snprintf(out + n, cap - n, " Last seen %s%d.%05d,%s%d.%05d", latI < 0 ? "-" : "", (int)(la / 10000000),
                      (int)((la % 10000000) / 100), lonI < 0 ? "-" : "", (int)(lo / 10000000), (int)((lo % 10000000) / 100));
    }
    if (n < 0)
        return 0;
    return (size_t)n < cap ? (size_t)n : cap - 1;
}

// ---------------------------------------------------------------------------------------------

void HomeWatch::reset()
{
    if (home_)
        changed_ = true;
    home_ = false;
    strong_ = false;
}

void HomeWatch::leave()
{
    home_ = false;
    changed_ = true;
    strong_ = false;
}

void HomeWatch::onSighting(int rssiDbm, uint32_t nowMs)
{
    if (home_ && rssiDbm >= threshold_ - kStayMarginDb)
        lastStayMs_ = nowMs;
    if (rssiDbm >= threshold_) {
        if (!strong_ || nowMs - lastStrongMs_ > kLeaveMs) {
            strong_ = true; // a new run, after a weak reading or a gap
            strongSinceMs_ = nowMs;
        }
        lastStrongMs_ = nowMs;
    } else {
        strong_ = false; // one weak reading breaks the run
    }
}

bool HomeWatch::tick(uint32_t nowMs, bool allowed)
{
    if (home_) {
        if (!allowed || nowMs - lastStayMs_ > kLeaveMs)
            leave();
    } else if (allowed && strong_ && nowMs - lastStrongMs_ <= kLeaveMs && nowMs - strongSinceMs_ >= kEnterMs) {
        home_ = true;
        changed_ = true;
        lastStayMs_ = nowMs;
    }
    const bool changed = changed_;
    changed_ = false;
    return changed;
}

// ---------------------------------------------------------------------------------------------

void AnchorRange::reset()
{
    if (inRange_)
        changed_ = true;
    inRange_ = false;
    heard_ = false;
}

void AnchorRange::onSighting(int rssiDbm, uint32_t nowMs)
{
    lastRssi_ = static_cast<int8_t>(rssiDbm < -127 ? -127 : rssiDbm > 127 ? 127 : rssiDbm);
    lastHeardMs_ = nowMs;
    heard_ = true;
    // In range from a reading at the threshold; once in range, one within the margin keeps it.
    if (rssiDbm >= threshold_ || (inRange_ && rssiDbm >= threshold_ - kStayMarginDb)) {
        if (!inRange_)
            changed_ = true;
        inRange_ = true;
        lastStayMs_ = nowMs;
    }
}

bool AnchorRange::tick(uint32_t nowMs)
{
    if (inRange_ && nowMs - lastStayMs_ > kLeaveMs) {
        inRange_ = false;
        changed_ = true;
    }
    const bool changed = changed_;
    changed_ = false;
    return changed;
}

int8_t AnchorRange::latest(uint32_t nowMs) const
{
    return heard_ && nowMs - lastHeardMs_ <= kLeaveMs ? lastRssi_ : static_cast<int8_t>(-128);
}

} // namespace geocollar
