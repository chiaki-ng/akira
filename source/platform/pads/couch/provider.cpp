#include "platform/pads/couch/provider.hpp"

#include <algorithm>
#include <utility>

#include "log/log.hpp"
#include "platform/pad_settings/hid/provider.hpp"
#include "platform/pads/couch/pad_path_hos.hpp"
#include "platform/pads/pad_art.hpp"
#include "play/controller_settings.hpp"
#include "play/input_manager.hpp"

namespace akira::platform::couch
{

CouchPadProvider::CouchPadProvider(const play::ControllerSettings& controllers, platform::PadRumble& rumble)
    : m_controllers(controllers)
    , m_rumble(rumble)
{
}

void CouchPadProvider::open()
{
    setPathLocked(defaultPath());

    if (m_bound_npad == kNoNpad)
        return;

    const HidNpadIdType wanted = std::exchange(m_bound_npad, kNoNpad);
    for (const auto& desc : scan()) {
        if (desc.npad != wanted)
            continue;
        m_bound_npad = wanted;
        setPathLocked(makePath(desc));
        break;
    }
}

void CouchPadProvider::close()
{
    if (m_path) {
        m_path.reset();
        ++m_path_generation;
    }
}

platform::Pad* CouchPadProvider::acquire(Callbacks& callbacks)
{
    pollPadArrivals(callbacks);
    pollCouchClaim(callbacks);

    if (!m_path)
        return nullptr;

    m_path->setExcludedNpads(couchNpadMask());
    return m_path.get();
}

platform::Pad* CouchPadProvider::current()
{
    return m_path.get();
}

std::vector<platform::PadDescription> CouchPadProvider::scanPads() const
{
    return scan();
}

play::RumbleProfile CouchPadProvider::primaryRumbleProfile() const
{
    const std::vector<platform::PadDescription> pads = scan();
    if (pads.empty())
        return m_controllers.rumbleProfile(play::kRumbleKeyDefault);

    return m_controllers.rumbleProfile(
        hid::HidPadSettingsProvider::resolveKey(m_controllers, pads.front().kind == platform::PadPathKind::JoyCon));
}

std::vector<platform::PadDescription> CouchPadProvider::scan()
{
    static constexpr HidNpadIdType scanOrder[] = {
        HidNpadIdType_Handheld,
        HidNpadIdType_No1,
        HidNpadIdType_No2,
        HidNpadIdType_No3,
        HidNpadIdType_No4,
    };

    std::vector<platform::PadDescription> out;

    for (const HidNpadIdType npad : scanOrder) {
        PadState probe{};
        padInitialize(&probe, npad);
        padUpdate(&probe);

        if (!padIsConnected(&probe))
            continue;

        const uint64_t styleSet = padGetStyleSet(&probe);

        platform::PadDescription desc;
        desc.npad        = npad;
        desc.caps.gyro   = true;
        desc.caps.rumble = true;

        if (styleSet & HidNpadStyleTag_NpadHandheld) {
            desc.kind  = platform::PadPathKind::JoyCon;
            desc.style = HidNpadStyleTag_NpadHandheld;
            desc.label = "Handheld";
        } else if (styleSet & HidNpadStyleTag_NpadFullKey) {
            desc.kind  = platform::PadPathKind::SwitchPro;
            desc.style = HidNpadStyleTag_NpadFullKey;
            desc.label = "Controller";
        } else if (styleSet & HidNpadStyleTag_NpadJoyDual) {
            desc.kind  = platform::PadPathKind::JoyCon;
            desc.style = HidNpadStyleTag_NpadJoyDual;
            desc.label = "Joy-Con (L/R)";
        } else {
            continue;
        }

        desc.caps.battery = desc.kind == platform::PadPathKind::JoyCon;
        out.push_back(desc);
    }

    return out;
}

std::unique_ptr<PadPath> CouchPadProvider::makePath(const platform::PadDescription& desc) const
{
    if (desc.kind == platform::PadPathKind::SwitchPro)
        return std::make_unique<SwitchProPath>(desc.npad, m_controllers, m_rumble);
    return std::make_unique<JoyConPath>(desc.npad, desc.style, m_controllers, m_rumble);
}

std::unique_ptr<PadPath> CouchPadProvider::defaultPath() const
{
    return std::make_unique<LegacyPadPath>(m_controllers, m_rumble);
}

void CouchPadProvider::setPathLocked(std::unique_ptr<PadPath> path)
{
    if (!path)
        return;

    if (m_path)
        m_path->sendRumble(0.0f, 0.0f, 0.0f, 0.0f);
    m_path = std::move(path);
    ++m_path_generation;

    log::info("InputManager: input path is now {}", m_path->label());
}

PadPathInfo CouchPadProvider::pathInfo() const
{
    std::lock_guard<std::mutex> lock(mutex());

    PadPathInfo info;
    info.generation = m_path_generation;
    if (!m_path)
        return info;

    info.available = true;
    info.kind = m_path->kind();
    return info;
}

std::vector<platform::PadDescription> CouchPadProvider::describePads()
{
    return scan();
}

uint64_t CouchPadProvider::heldButtons(HidNpadIdType npad)
{
    PadState pad{};
    padInitializeWithMask(&pad, 1UL << (uint32_t)npad);
    padUpdate(&pad);
    return padGetButtons(&pad);
}

bool CouchPadProvider::holdsPickCombo(HidNpadIdType npad) const
{
    const uint64_t held = heldButtons(npad);
    const auto both = [held](uint64_t first, uint64_t second) { return (held & first) && (held & second); };
    return both(HidNpadButton_L, HidNpadButton_R) || both(HidNpadButton_ZL, HidNpadButton_ZR)
        || both(HidNpadButton_AnySL, HidNpadButton_AnySR);
}

std::vector<int> CouchPadProvider::batteryLevels(const platform::PadDescription& pad) const
{
    if (!pad.caps.battery)
        return {};
    if (platform::PadArt::twoBatteries(pad))
    {
        HidPowerInfo left{};
        HidPowerInfo right{};
        hidGetNpadPowerInfoSplit(pad.npad, &left, &right);
        return { static_cast<int>(left.battery_level), static_cast<int>(right.battery_level) };
    }
    HidPowerInfo info{};
    hidGetNpadPowerInfoSingle(pad.npad, &info);
    return { static_cast<int>(info.battery_level) };
}

void CouchPadProvider::selectNpad(HidNpadIdType npad)
{
    std::lock_guard<std::mutex> lock(mutex());

    for (const auto& desc : scan()) {
        if (desc.npad != npad)
            continue;

        auto path = makePath(desc);
        m_bound_npad = npad;

        log::info("InputManager: using {} on npad {}", path->label(), (int)npad);
        setPathLocked(std::move(path));
        return;
    }

    log::warning("InputManager: npad {} no longer present, falling back to default", (int)npad);
    setPathLocked(defaultPath());
}

uint8_t CouchPadProvider::couchJoinLocked(HidNpadIdType npad)
{
    if (npad == m_bound_npad)
        return kNoCouchSlot;
    if (const auto existing = m_couch_roster.find(npad); existing != m_couch_roster.end())
        return existing->second;
    for (uint8_t slot = 1; slot < libchiaking::controllers::SeatNumber::count; slot++)
    {
        if (!slotTakenLocked(slot))
        {
            m_couch_roster[npad] = slot;
            return slot;
        }
    }
    return kNoCouchSlot;
}

bool CouchPadProvider::slotTakenLocked(uint8_t slot) const
{
    return m_reserved_slots.contains(slot)
        || std::ranges::any_of(m_couch_roster, [slot](const auto& entry) { return entry.second == slot; });
}

bool CouchPadProvider::reserveSeat(uint8_t slot)
{
    std::lock_guard<std::mutex> lock(mutex());
    if (slotTakenLocked(slot))
        return false;
    m_reserved_slots.insert(slot);
    return true;
}

void CouchPadProvider::releaseSeat(uint8_t slot)
{
    std::lock_guard<std::mutex> lock(mutex());
    m_reserved_slots.erase(slot);
}

uint64_t CouchPadProvider::couchNpadMask() const
{
    uint64_t mask = 0;
    for (const auto& entry : m_couch_roster)
        mask |= 1UL << (uint32_t)entry.first;
    return mask;
}

void CouchPadProvider::couchLeave(HidNpadIdType npad)
{
    std::lock_guard<std::mutex> lock(mutex());
    couchLeaveLocked(npad);
}

void CouchPadProvider::couchLeaveLocked(HidNpadIdType npad)
{
    m_couch_roster.erase(npad);
    m_secondary_paths.erase(npad);
    m_secondary_missing_since.erase(npad);
}

uint8_t CouchPadProvider::couchPadCountLocked() const
{
    uint8_t count = 1;
    for (const auto& entry : m_couch_roster)
        count = std::max<uint8_t>(count, static_cast<uint8_t>(entry.second + 1));
    return count;
}

uint8_t CouchPadProvider::CouchPadIndexForController(HidNpadIdType npad)
{
    std::lock_guard<std::mutex> lock(mutex());
    if (npad == m_bound_npad)
        return 0;
    if (const auto it = m_couch_roster.find(npad); it != m_couch_roster.end())
        return it->second;
    return kNoCouchSlot;
}

void CouchPadProvider::readSecondaryPads(play::InputManager& input, std::span<libchiaking::controllers::ControllerInput> states, uint8_t& count)
{
    Callbacks callbacks;
    std::unique_lock<std::mutex> lock(mutex());
    if (m_couch_roster.empty())
    {
        m_secondary_paths.clear();
        m_couch_pads.clear();
        count = couchPadCountLocked();
        return;
    }
    const auto now = timing::Clock::now();
    if (m_couch_pads.empty() || now - m_couch_pads_read >= play::DirectDiscoveryPeriod)
    {
        m_couch_pads = scan();
        m_couch_pads_read = now;
    }
    std::vector<std::pair<HidNpadIdType, uint8_t>> disconnected;

    for (const auto& [npad, slot] : m_couch_roster)
    {
        if (slot == 0 || slot >= states.size())
            continue;

        states[slot].set_idle();
        if (slot + 1 > count)
            count = (uint8_t)(slot + 1);

        const auto found = std::ranges::find(m_couch_pads, npad, &platform::PadDescription::npad);
        if (found == m_couch_pads.end())
        {
            auto [missing, firstMiss] = m_secondary_missing_since.try_emplace(npad, now);
            if (firstMiss)
                log::warning("Couch: slot {} npad {} disappeared; sending idle input", (int)slot, (int)npad);
            if (now - missing->second >= timing::DisconnectGrace)
                disconnected.emplace_back(npad, slot);
            continue;
        }

        m_secondary_missing_since.erase(npad);

        auto& cached = m_secondary_paths[npad];
        if (!cached)
            cached = makePath(*found);
        cached->poll();
        input.applyPadInput(*cached, states[slot].state());
    }

    for (const auto& entry : disconnected)
    {
        log::warning("Couch: removing disconnected slot {} npad {}", (int)entry.second, (int)entry.first);
        couchLeaveLocked(entry.first);
        if (m_on_couch_disconnected) {
            auto callback = m_on_couch_disconnected;
            callbacks.emplace_back([callback, entry]() { callback(entry.first, entry.second); });
        }
    }

    count = couchPadCountLocked();

    std::erase_if(m_secondary_paths, [this](const auto& entry) { return !m_couch_roster.contains(entry.first); });

    lock.unlock();
    for (auto& callback : callbacks)
        callback();
}

std::map<HidNpadIdType, uint8_t> CouchPadProvider::couchRoster() const
{
    std::lock_guard<std::mutex> lock(mutex());
    return m_couch_roster;
}

float CouchPadProvider::couchClaimProgress() const
{
    std::lock_guard<std::mutex> lock(mutex());

    if (!m_couch_claim_active)
        return 0.0f;

    const auto now = timing::Clock::now();
    float bestProgress = 0.0f;
    for (const auto& entry : m_claim_started_at)
        bestProgress = std::max(bestProgress, timing::progress(entry.second, now, timing::CouchClaimHold));
    return bestProgress;
}

void CouchPadProvider::setOnCouchJoined(std::function<void(HidNpadIdType, uint8_t)> callback)
{
    std::lock_guard<std::mutex> lock(mutex());
    m_on_couch_joined = std::move(callback);
}

void CouchPadProvider::setOnCouchDisconnected(std::function<void(HidNpadIdType, uint8_t)> callback)
{
    std::lock_guard<std::mutex> lock(mutex());
    m_on_couch_disconnected = std::move(callback);
}

void CouchPadProvider::setOnPadArrived(std::function<void(HidNpadIdType)> callback)
{
    std::lock_guard<std::mutex> lock(mutex());
    m_on_pad_arrived = std::move(callback);
}

HidNpadIdType CouchPadProvider::boundNpad() const
{
    std::lock_guard<std::mutex> lock(mutex());
    return m_bound_npad;
}

void CouchPadProvider::resolvePadArrival()
{
    std::lock_guard<std::mutex> lock(mutex());
    m_arrival_pending = false;
}

void CouchPadProvider::beginCouchJoin()
{
    std::lock_guard<std::mutex> lock(mutex());
    m_couch_claim_active = true;
    m_claim_started_at.clear();
}

void CouchPadProvider::cancelCouchJoin()
{
    std::lock_guard<std::mutex> lock(mutex());
    m_couch_claim_active = false;
    m_arrival_pending = false;
    m_claim_started_at.clear();
}

void CouchPadProvider::tickCouchClaim()
{
    Callbacks callbacks;
    std::unique_lock<std::mutex> lock(mutex());
    pollCouchClaim(callbacks);
    lock.unlock();
    for (auto& callback : callbacks)
        callback();
}

bool CouchPadProvider::isClaimableNpad(HidNpadIdType npad) const
{
    std::lock_guard<std::mutex> lock(mutex());
    return isClaimableNpadLocked(npad);
}

bool CouchPadProvider::isClaimableNpadLocked(HidNpadIdType npad) const
{
    if (npad == m_bound_npad)
        return false;
    if ((uint32_t)npad >= 8)
        return false;
    return true;
}

void CouchPadProvider::pollPadArrivals(Callbacks& callbacks)
{
    const auto now = timing::Clock::now();
    if (!m_arrival_cadence.due(now))
        return;

    static constexpr HidNpadIdType kArrivalScan[] = {
        HidNpadIdType_No1,
        HidNpadIdType_No2,
        HidNpadIdType_No3,
        HidNpadIdType_No4,
    };

    uint32_t mask = 0;
    for (const HidNpadIdType npad : kArrivalScan)
    {
        PadState probe{};
        padInitializeWithMask(&probe, 1UL << (uint32_t)npad);
        padUpdate(&probe);
        if (padIsConnected(&probe))
            mask |= 1UL << (uint32_t)npad;
    }

    const uint32_t previous = m_connected_mask;
    m_connected_mask = mask;
    m_announced_mask &= mask;

    if (!m_arrival_primed)
    {
        m_arrival_primed = true;
        m_announced_mask = mask;
        return;
    }

    if (!m_on_pad_arrived)
        return;

    const uint32_t arrived = mask & ~previous & ~m_announced_mask;
    if (!arrived)
        return;

    for (const HidNpadIdType npad : kArrivalScan)
    {
        const uint32_t bit = 1UL << (uint32_t)npad;
        if (!(arrived & bit))
            continue;
        if (npad == m_bound_npad)
            continue;
        if (m_couch_roster.contains(npad))
            continue;

        m_announced_mask |= bit;
        m_arrival_pending = true;
        log::info("Couch: controller appeared on npad {}", (int)npad);
        auto callback = m_on_pad_arrived;
        callbacks.emplace_back([callback, npad]() { callback(npad); });
        return;
    }
}

void CouchPadProvider::pollCouchClaim(Callbacks& callbacks)
{
    if (!m_couch_claim_active)
        return;

    const auto pads = scan();
    const auto now = timing::Clock::now();
    std::erase_if(m_claim_started_at, [&pads](const auto& entry) {
        return std::ranges::find(pads, entry.first, &platform::PadDescription::npad) == pads.end();
    });
    for (const auto& desc : pads)
    {
        const HidNpadIdType npad = desc.npad;
        if (!isClaimableNpadLocked(npad))
            continue;
        if (m_couch_roster.contains(npad))
            continue;

        const uint64_t btns = heldButtons(npad);
        const bool combo = (btns & HidNpadButton_ZL) && (btns & HidNpadButton_ZR);

        if (!combo)
        {
            m_claim_started_at.erase(npad);
            continue;
        }

        auto [started, firstSample] = m_claim_started_at.try_emplace(npad, now);
        if (firstSample || now - started->second < timing::CouchClaimHold)
            continue;

        const uint8_t slot = couchJoinLocked(npad);
        m_claim_started_at.clear();
        m_couch_claim_active = false;
        if (slot != kNoCouchSlot && m_on_couch_joined) {
            auto callback = m_on_couch_joined;
            callbacks.emplace_back([callback, npad, slot]() { callback(npad, slot); });
        }
        return;
    }
}

}
