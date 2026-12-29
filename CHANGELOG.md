# Changelog

## Unreleased

- [FO4] Fixed the order of walk and blend entries in AnimationSpeedInfo files from `-GenerateAnimInfo`. Regenerate the files. (#306)
- [FO4] Fixed the crash on an NPC with two of the same melee weapon (FaceGen export).
- [SSE] Fixed AA when active gizmo mode.
- [SSE] Fixed saves OFST patch, no applied due to the introduction of important patches inside the EditorAPI.
- [SSE] Fixed toggled Markers in Show/Hide window.
- [SSE] Added show/hide toolbar.
- [SSE] Fixed invalid matrix perspective if the render window was attached at startup.
- [SSE] Fixed broken docking if the window is reduced below an acceptable level.
- [SSE] Common fixes module docking.
- [SSE] Fixed crash in "Validate room/portal alignment" with a deleted room marker.
- [SSE] Fixed facegen patch for CK 1.5.

## FO4 0.6 b862
- [FO4] Fixed markers, such as leveled actors, showing after a cell load when Markers is off.
- [FO4] Fixed the crash on "Snap to Grid" and connect point toggles when a loaded mesh has an unnamed child node. The console names the mesh and reference.
- [FO4] Remove TAA, optimized FXAA. For more quality pics.
- [FO4] Added hide/show ground plane in Model Window preview.
- [FO4] Fixed behavior graph for animation fire or another thing, now animation works with hk enabled.
- [FO4] Fixed pixelated previews when the Render Window is smaller than the preview.
- [FO4] Fixed broken docking if the window is reduced below an acceptable level.
- [FO4] Common fixes module docking.

## SSE 0.6 b821
- [SSE] Remove TAA, optimized FXAA. For more quality pics.
- [SSE] Added hide/show ground plane in Model Window preview.
- [SSE] Fixed BSString::Append for BSStringMemoryLeaks patch, now BSString truncate more than 64K string and fixed crashes CK.
- [SSE] Apply AA for preview window's.
- [SSE] Saves OFST for plugins.
- [SSE] Fixed the Render Window after leaving the orthographic view: the near clip stayed at 1000, resizing in ortho needed two presses of the toggle, and the title kept the old view mode.
- [SSE] Fixed the crash and corrupted plugin when saving a door with entries in "Randomly Teleports to these Interiors / Worldspaces only" (#59).