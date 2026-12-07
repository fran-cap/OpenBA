// ============================================================================
// src/ext/pile_single_group/pile_single_group.h -- fix.pile_single_group (fix tier, default ON)
// ============================================================================
// NOT RETAIL. docs/retail_bugs.md §38.
//
// A stockpile (StorageDisplayComponent) draws each stored good with a mesh of the good's model.
// A barn is data only: it shows sprites and quantities and never reads a mesh. Group [0] is the
// mesh a good has when it is created and lies on the ground waiting to be carried to storage;
// group [1] holds the pile meshes shown when it is stacked in a stockpile, picked by how full the
// pile is. StorageDisplayComponent::SetPileMesh (retail 0x1400562b0) reads group [1] with no test
// of the model's group count. A model with a single group (most goods of a large mod have no
// pile meshes) is then read past the end of its group array, and the pile's mesh is whatever
// bytes follow it: the game faults in the access, or in the mesh that was read.
//
// With the row on, a model with one group shows its own mesh as the pile (group [0]), and a
// model with no group shows nothing. A model with two or more groups is read as retail reads it.
// With the row off, group [1] is read whatever the count, as retail does.
// ============================================================================
#pragma once

namespace Ext {
namespace PileSingleGroup {

// The group of a model's mesh groups that SetPileMesh reads. `groupCount` is the model's
// ModelDescription::_meshGroupCount, `fixOn` the row. A negative result means there is no group to
// read: the pile shows no mesh.
inline int GroupIndex(int groupCount, bool fixOn) {
    if (!fixOn) {
        return 1;
    }
    if (groupCount >= 2) {
        return 1;
    }
    if (groupCount == 1) {
        return 0;
    }
    return -1;
}

}  // namespace PileSingleGroup
}  // namespace Ext
