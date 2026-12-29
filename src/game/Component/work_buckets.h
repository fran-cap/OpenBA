// src/game/Component/work_buckets.h -- the game's instance of WorkCandidates::BucketIndex
// (NOT RETAIL: faithful perf work, docs/extensions/handins/CACHE_SCHED.md section 1)
//
// The jobs of each WorkScheduler profession bucket, kept in the idle search's walk order beside retail's id tree
// (WorkSchedulerBucket::entries), which stays the structure every other reader uses and is unchanged.
//
// Who must call what (a writer that does not leaves the idle citizens a wrong job list):
//   a job enters a bucket's id tree   NoteInsert, after Work::_workId / _queueOrder are set
//   a job leaves one                  NoteRemove, before either changes and before the Work dies
//   a filed Work's _workId or         InvalidateAll
//     _queueOrder changes
//   a Work dies and no bucket under   NoteStranded, before the Work dies
//     its GetTarget held it
//   the buckets are loaded or freed   DropAll
// Work::_entity needs no call: it is set by the constructor and by the load stream only. Work::_lastRejectStep
// needs none as long as it is only ever set to WorkScheduler::stepCount.
// The COMPPROF=4 shadows "WorkCandidates" and "WorkBucketStamp" check the list at each search.
#pragma once

#include "Component/WorkBucketIndex.h"
#include "Work/Work.h"

struct WorkSchedulerTree;   // Game/WorkScheduler.h
struct WorkSchedulerBucketNode;   // Game/WorkSchedulerNodes.h

namespace WorkBuckets {

struct WorkAccess {
    static int32_t     Id(const Work* w) { return w->_workId; }
    static int32_t     Cost(const Work* w) { return w->_queueOrder; }
    static const void* Owner(const Work* w) { return w->_entity.Get(); }
    static int32_t&    Stamp(Work* w) { return w->_lastRejectStep; }
};
using Index = ::WorkCandidates::BucketIndex<Work, WorkAccess>;

Index& Get();

void NoteInsert(const WorkSchedulerTree* bucket, Work* work);
void NoteRemove(const WorkSchedulerTree* bucket, Work* work);
void InvalidateAll();
void DropAll();

// The job `workId` was not in the bucket its GetTarget names: whichever bucket under `root` still has its node keeps
// that node after the Work is freed, as in retail.
void NoteStranded(const WorkSchedulerBucketNode* root, int32_t workId);

}  // namespace WorkBuckets
