#pragma once

class QWindow;

/**
 * @brief Platform-neutral window state integration.
 *
 * Business and UI code describe window roles and pinned state; each platform
 * backend maps them to its native window-management APIs.
 */
namespace Platform::Window {

/**
 * @brief Semantic role of a top-level window.
 */
enum class Role {
    Note,   ///< Sticky note window: frameless, no taskbar entry, shown on all desktops where supported.
    Overlay ///< Dock rail/preview overlay: non-activating, above, click-through.
};

/**
 * @brief Optional platform capabilities a window backend can provide.
 */
enum class Capability {
    KeepOnAllDesktops,
    SkipTaskbar,
    AlwaysOnTop,
    NonActivatingOverlay
};

/**
 * @brief Applies the initial window state for a role.
 * @param window Top-level window whose native window must exist or be created.
 * @param role Semantic role of the window.
 */
void prepare(QWindow *window, Role role);

/**
 * @brief Applies platform state now and again after the window is mapped.
 * @param window Top-level window.
 * @param role Semantic role of the window.
 * @param pinned Initial pinned state for note windows; overlays ignore it.
 */
void scheduleRefresh(QWindow *window, Role role, bool pinned = false);

/**
 * @brief Updates the always-on-top state without recreating the window.
 * @param window Top-level window.
 * @param pinned True to keep the window above normal windows.
 */
void setPinned(QWindow *window, bool pinned);

/**
 * @brief Reports whether a window capability is honored on this platform.
 */
bool supports(Capability capability);

} // namespace Platform::Window
