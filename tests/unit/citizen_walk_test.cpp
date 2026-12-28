// ============================================================================
// tests/unit/citizen_walk_test.cpp -- the windows' citizen walk (src/game/Component/citizen_walk.h)
// ============================================================================
// StatusIcon() against retail's FindComponent<StatusIconComponent> on random component lists: the
// handle set as CitizenComponent::Startup sets it (the first component of that type), and null (the
// find). The prefetches run over every index and change nothing.
// docs/extensions/handins/CACHE_DIALOGS.md
// ============================================================================
#include "unit.h"
#include "Component/citizen_walk.h"
#include "object/TypeInfo.h"

#include <cstdint>
#include <cstring>
#include <random>
#include <vector>

namespace {

uint32_t IconType(const void*) {
    return StatusIconComponent::TypeId();
}
uint32_t OtherType(const void*) {
    return 0x1234u;
}

struct Fake {
    static constexpr int kCitizens   = 24;
    static constexpr int kComponents = 6;

    void* iconTable[64];
    void* otherTable[64];
    alignas(16) uint8_t components[kCitizens * kComponents][sizeof(StatusIconComponent)];
    Object::InternalPtr<Component> lists[kCitizens][kComponents];
    alignas(16) uint8_t entities[kCitizens][sizeof(ComponentEntity)];
    alignas(16) uint8_t citizens[kCitizens][sizeof(CitizenComponent)];
    Object::InternalPtr<CitizenComponent> slots[kCitizens];
    Object::Factory factory;

    ComponentEntity* Entity(int i) { return reinterpret_cast<ComponentEntity*>(entities[i]); }
    CitizenComponent* Citizen(int i) { return reinterpret_cast<CitizenComponent*>(citizens[i]); }

    explicit Fake(std::mt19937& rng) {
        std::memset(components, 0, sizeof(components));
        std::memset(static_cast<void*>(lists), 0, sizeof(lists));
        std::memset(entities, 0, sizeof(entities));
        std::memset(citizens, 0, sizeof(citizens));
        std::memset(static_cast<void*>(slots), 0, sizeof(slots));
        for (void*& slot : iconTable) slot = reinterpret_cast<void*>(&IconType);
        for (void*& slot : otherTable) slot = reinterpret_cast<void*>(&OtherType);
        Object::Factory::_singleton = &factory;
        for (int i = 0; i < kCitizens; ++i) {
            const int count = 1 + static_cast<int>(rng() % kComponents);
            StatusIconComponent* first = nullptr;
            for (int k = 0; k < count; ++k) {
                uint8_t* component = components[i * kComponents + k];
                const bool isIcon = rng() % 3 == 0;   // sometimes two of them, sometimes none
                *reinterpret_cast<void***>(component) = isIcon ? iconTable : otherTable;
                *reinterpret_cast<uint8_t**>(&lists[i][k]) = component;
                if (isIcon && first == nullptr) first = reinterpret_cast<StatusIconComponent*>(component);
            }
            Entity(i)->_components._data = lists[i];
            Entity(i)->_components._size = count;
            Entity(i)->_components._capacity = count;
            *reinterpret_cast<ComponentEntity**>(&Citizen(i)->_entity) = Entity(i);
            // Startup's find, or a handle that was never set
            const bool linked = rng() % 4 != 0;
            *reinterpret_cast<StatusIconComponent**>(&Citizen(i)->statusIcon) = linked ? first : nullptr;
            *reinterpret_cast<CitizenComponent**>(&slots[i]) = Citizen(i);
        }
    }
    ~Fake() { Object::Factory::_singleton = nullptr; }
};

int g_reports = 0;
int g_wrong   = 0;

}  // namespace

UNIT_TEST(citizen_walk_status_icon_equals_find_component) {
    std::mt19937 rng(197);
    int found = 0, missing = 0;
    for (int round = 0; round < 500; ++round) {
        Fake town(rng);
        std::vector<uint8_t> before(reinterpret_cast<uint8_t*>(town.citizens),
                                    reinterpret_cast<uint8_t*>(town.citizens) + sizeof(town.citizens));
        for (int i = 0; i < Fake::kCitizens; ++i) {
            CitizenWalk::Prefetch<offsetof(CitizenComponent, age), offsetof(CitizenComponent, description)>(
                town.slots, i, Fake::kCitizens);
            CitizenWalk::PrefetchStatusIcon(town.slots, i, Fake::kCitizens);
            const StatusIconComponent* want = town.Entity(i)->FindComponent<StatusIconComponent>();
            CHECK(CitizenWalk::StatusIcon(town.Citizen(i)) == want);
            if (want != nullptr) ++found;
            else ++missing;
        }
        CHECK(std::memcmp(before.data(), town.citizens, sizeof(town.citizens)) == 0);
    }
    CHECK(found > 1000 && missing > 1000);
}

// COMPPROF=4: a handle that is not the first match is reported, and the find's answer is used.
UNIT_TEST(citizen_walk_shadow_reports_a_wrong_handle) {
    std::mt19937 rng(3);
    Fake town(rng);
    StatusIconComponent* stray = reinterpret_cast<StatusIconComponent*>(town.components[0]);
    int linked = 0;
    for (int i = 1; i < Fake::kCitizens; ++i) {
        *reinterpret_cast<StatusIconComponent**>(&town.Citizen(i)->statusIcon) = stray;
        ++linked;
    }
    g_reports = 0;
    g_wrong = 0;
    CitizenWalk::g_report = [](bool ok, long long) {
        ++g_reports;
        if (!ok) ++g_wrong;
    };
    CitizenWalk::g_verify = 1;
    for (int i = 1; i < Fake::kCitizens; ++i)
        CHECK(CitizenWalk::StatusIcon(town.Citizen(i)) == town.Entity(i)->FindComponent<StatusIconComponent>());
    CitizenWalk::g_verify = 0;
    CitizenWalk::g_report = nullptr;
    CHECK_EQ(g_reports, linked);
    CHECK_EQ(g_wrong, linked);
}
