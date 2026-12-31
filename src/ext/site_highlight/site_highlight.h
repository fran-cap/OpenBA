#pragma once
// ============================================================================
// src/ext/site_highlight/site_highlight.h -- ext.site_highlight (class A, off by default)
// ============================================================================
// NOT RETAIL. docs/extensions/handins/SITEHIGHLIGHT.md. While something is being built, the gold line of the
// game's own highlight runs round its tiles and a faint gold lies on them, seen through trees and buildings: sites, fields, pastures, bridges,
// paused ones and ordered roads. A picture only: nothing is saved and nothing in the simulation reads it.
// ============================================================================

namespace Graphics { class Camera; }
namespace Video { class Context; }

namespace Ext {
namespace SiteHighlight {

// GameUpdateLoop::Draw step 11 (and ext.render_pipe's copy of it), before the player's tool draws. `camera` is the
// one the frame is drawn with: under ext.render_pipe the game's own may be a frame ahead. Does nothing while the row
// is off.
void Draw(Video::Context& context, const Graphics::Camera& camera);

// The vertices Draw is handing over at this moment, null outside it: ext.render_pipe records them from here, the
// context's stream is slow to read back (ui_layer.cpp).
const void* OpenVertices();

}  // namespace SiteHighlight
}  // namespace Ext
