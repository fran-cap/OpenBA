// src/game/Component/WorkBucketIndex.h -- each profession bucket's jobs kept in the idle search's walk order
// (NOT RETAIL: faithful perf work, docs/extensions/handins/CACHE_SCHED.md section 1)
//
// Standard C++ with no game types, so the unit tests build it (tests/unit/work_bucket_index_test.cpp). The
// game's instance is Component/work_buckets.h; its reader is Helper_sub_79b0_Kept (citizenai_housing_idle.cpp).
//
// The idle work search visits a bucket's jobs in the order (cost Work +0x24, id Work +0x20). WORKCAND showed that
// this order is a function of the SET of jobs (WorkCandidateList.h), but the list was still built for each
// search: one scattered id-tree node and one scattered Work per job. Here the list outlives the search. Every
// change of a bucket is told to it (NoteInsert / NoteRemove, or Invalidate* where the keys move), so a search
// reads one 32-byte entry per job and nothing else for a job already rejected in this step.
//
// The reject stamp (Work +0x2C) is mirrored one way only. Outside the constructor a stamp is only ever set to the
// scheduler's current step, so an entry that says "rejected in this step" stays true for the step; an entry that
// says anything else proves nothing and the job's own stamp is read.
//
// A walk runs game code that can post, finish or move jobs, and retail walks a snapshot. So a walk holds the
// list by reference count, and a change while it is held goes into a copy.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "Component/WorkCandidateList.h"   // WorkCandidates::Key, CandidateList

namespace WorkCandidates {

// Access: static Id(const Item*), Cost(const Item*), Owner(const Item*) (compared only), Stamp(Item*) (an
// int32_t&).
template <class Item, class Access>
class BucketIndex {
public:
    struct Entry {
        int64_t     key;           // Key(cost, id)
        Item*       item;          // the job; null = it left the bucket (skipped, taken out by a later Acquire)
        const void* owner;         // the job's entity (Work +0x10), fixed before the job is posted
        int32_t     rejectedStep;  // equal to the current step: the job's stamp is too. Else unknown
        int32_t     pad;
    };
    static_assert(sizeof(Entry) == 32, "two jobs per cache line");
    using List = std::vector<Entry>;
    using ListRef = std::shared_ptr<List>;

    // The cost half of a key (the inverse of WorkCandidates::Key).
    static int32_t CostOf(const Entry& e) { return static_cast<int32_t>(e.key >> 32); }

    // The bucket's list, built if it is not current. `count` is the bucket tree's own count: a list that has
    // another one is not trusted. feed(push) calls push(Item*) for each job in the id tree's order.
    template <class Feed>
    ListRef Acquire(const void* bucket, int32_t count, Feed feed) {
        Slot* s = Find(bucket);
        if (s == nullptr) {
            slots_.push_back(Slot{bucket, nullptr, 0, 0, false, false});
            s = &slots_.back();
        }
        if (!s->current || s->count != count) {
            Rebuild(*s, count, feed);
        } else if (s->left > kLeftKept && s->left * 4 > s->list->size() && s->list.use_count() == 1) {
            Compact(*s);
        }
        return s->list;
    }

    // A job was filed in the bucket: call after its id and cost are set.
    void NoteInsert(const void* bucket, Item* item) {
        ++version_;
        Slot* s = Find(bucket);
        if (s == nullptr || !s->current) {
            return;
        }
        List& list = Writable(*s);
        const Entry e = Make(item);
        ++s->count;
        if (list.empty() || list.back().key < e.key) {
            list.push_back(e);   // a fresh post takes the next queue order: the usual case
            return;
        }
        const auto at = LowerBound(list, e.key);
        if (at->key == e.key && at->item == nullptr) {
            *at = e;   // the key's old job left
            --s->left;
            return;
        }
        if (at->key == e.key) {
            s->current = false;   // which of two equal keys stays is the build's rule: let it decide
            return;
        }
        list.insert(at, e);
    }

    // A job is about to leave the bucket: call while its id and cost are still the filed ones.
    void NoteRemove(const void* bucket, Item* item) {
        ++version_;
        Slot* s = Find(bucket);
        if (s == nullptr || !s->current) {
            return;
        }
        List& list = Writable(*s);
        const auto at = LowerBound(list, Key(Access::Cost(item), Access::Id(item)));
        --s->count;
        if (at == list.end() || at->item != item) {
            s->current = false;
            return;
        }
        at->item = nullptr;   // an erase would move the whole tail for each finished job
        ++s->left;
    }

    // The keys of jobs already filed changed, in any bucket: every list is built again when next asked for.
    void InvalidateAll() {
        ++version_;
        for (Slot& s : slots_) {
            s.current = false;
        }
    }

    // A job is about to die while the bucket's id tree keeps its node. From then on each search of the bucket reads
    // the tree and its jobs again, as retail does: the dead job's memory can become another job, with another
    // key, and nobody is told. Until DropAll.
    void NoteStranded(const void* bucket) {
        ++version_;
        Slot* s = Find(bucket);
        if (s == nullptr) {
            slots_.push_back(Slot{bucket, nullptr, 0, 0, false, true});
            return;
        }
        s->current = false;
        s->stranded = true;
    }

    // The buckets themselves are gone (a world's teardown or load): their addresses can be used again.
    void DropAll() {
        ++version_;
        slots_.clear();
    }

    // Moves on every change of any bucket.
    uint64_t Version() const { return version_; }

    // How often a list was built (the tests' and the shadow's count).
    uint64_t Rebuilds() const { return rebuilds_; }

    // Retail's walk (0x1400f7b60) over a list: visit(item) is Validate and Execute. 2 ends the walk with success,
    // 1 stamps the job as rejected in this step. `owner`: only that entity's jobs (null: every job). Until
    // the visits change a bucket the entries' stamps are used; after that each job's own is read, as retail
    // reads it. step() is read again for each job, as retail does.
    template <class Step, class Visit>
    bool Walk(List& list, const void* owner, Step step, Visit visit) const {
        const uint64_t version = version_;
        for (size_t i = 0; i < list.size(); ++i) {
            Entry& e = list[i];
            if (e.item == nullptr || (owner != nullptr && e.owner != owner)) {
                continue;
            }
            if (e.rejectedStep == step() && version == version_) {
                continue;
            }
            int32_t& stamp = Access::Stamp(e.item);
            if (stamp != step()) {
                const int r = visit(e.item);
                if (r == 2) {
                    return true;
                }
                if (r != 1) {
                    continue;
                }
                stamp = step();
            }
            e.rejectedStep = step();
        }
        return false;
    }

private:
    static constexpr size_t kLeftKept = 16;   // not worth taking out below this

    struct Slot {
        const void* bucket;
        ListRef     list;
        int32_t     count;     // the bucket tree's count the list stands for
        size_t      left;      // the entries whose job left
        bool        current;
        bool        stranded;  // the tree holds a dead job: no list of it is kept (NoteStranded)
    };

    struct IdOf {
        int32_t operator()(const Item* item) const { return Access::Id(item); }
    };

    Slot* Find(const void* bucket) {
        for (Slot& s : slots_) {
            if (s.bucket == bucket) {
                return &s;
            }
        }
        return nullptr;
    }

    static Entry Make(Item* item) {
        Entry e;
        e.key = Key(Access::Cost(item), Access::Id(item));
        e.item = item;
        e.owner = Access::Owner(item);
        e.rejectedStep = Access::Stamp(item);
        e.pad = 0;
        return e;
    }

    static typename List::iterator LowerBound(List& list, int64_t key) {
        return std::lower_bound(list.begin(), list.end(), key,
                                [](const Entry& e, int64_t k) { return e.key < k; });
    }

    // The list to change: the slot's own, or a copy when a walk still holds it.
    static List& Writable(Slot& s) {
        if (s.list.use_count() > 1) {
            s.list = std::make_shared<List>(*s.list);
        }
        return *s.list;
    }

    static void Compact(Slot& s) {
        List& list = *s.list;
        list.erase(std::remove_if(list.begin(), list.end(), [](const Entry& e) { return e.item == nullptr; }),
                   list.end());
        s.left = 0;
    }

    template <class Feed>
    void Rebuild(Slot& s, int32_t count, Feed feed) {
        ++rebuilds_;
        build_.Clear();
        size_t filed = 0;
        feed([this, &filed](Item* item) {
            build_.Stage(item, Access::Cost(item));
            ++filed;
        });
        build_.Commit();
        if (s.list == nullptr || s.list.use_count() > 1) {
            s.list = std::make_shared<List>();
        }
        s.list->clear();
        s.list->reserve(build_.Size());
        for (size_t i = 0; i < build_.Size(); ++i) {
            s.list->push_back(Make(build_.At(i).item));
        }
        s.count = count;
        s.left = 0;
        // A dropped repeat (one job filed twice) has no entry to keep in step: such a list serves this search only.
        s.current = build_.Size() == filed && !s.stranded;
    }

    std::vector<Slot>         slots_;   // one per profession that was ever searched: about twenty
    CandidateList<Item, IdOf> build_;
    uint64_t                  version_ = 0;
    uint64_t                  rebuilds_ = 0;
};

}  // namespace WorkCandidates
