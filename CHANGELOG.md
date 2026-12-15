# Changelog

## NEXT
+ Several screens: drop a panel (tab or rail button) outside the GCS, or right click it: *Open in a new window*, e.g. for another screen; more panels can be dropped in it and it can be split. The windows and the main window open again on their screen, at their place and size, per layout file (on the main screen if that screen is gone; on Wayland only under XWayland). Closing a window puts its panels back
+ Layout: the windows are `<window>` elements next to each other, the first one being the main window (`<layout>` of older files is read as a `<window>`); the others e.g. `<window screen="HDMI-1" maximized="true"><tabs>...</tabs></window>` for the video and the PFD on a second screen, as in the new `multi_screen_layout.xml` (screen by name or number, size, position, maximized or full screen); moved by the user, it opens there next time (File > Reset panels: back to the file); closing one hides it, File > Windows shows it again. A panel the layout file has moved since the last start (e.g. into a new window) goes there
+ Monitors plugged in and out while the GCS runs: the windows of an unplugged monitor go to the main screen, and back when it is plugged in again (also windows that opened on the main screen because their screen was not connected); `QT_LOGGING_RULES="windows.debug=true"` shows where the windows go
+ F11 (or Full screen in the right click menu of a tab): a window full screen on its screen and back, for the panel windows, the windows of the layout and the main window; restored full screen at the next start (a Mark key set to F11 is ignored, with a warning)
+ Strips: a panel that can be moved (to another tab group, the map rail or a window on another screen) in the default and swarm layouts, as a tab group of its own without a tab bar (`<tabs bar="auto">`: no tab bar while such a panel is alone in a group, also in a window; right click: Open in a new window), taking the height of its content; in another layout, put the strips in a `<tabs>` of their own. The aircraft selector above the panels shows only when there are no strips in any window. Tab groups with an `id` no longer change the numbers of the others
+ Panel menu (right click on a tab, a rail button, or a panel without a tab bar such as the strips): *Move to* the map rail, the bottom of the map or another tab group (also an empty one), as dragging it does; *Always on top* for the panel windows and the windows of the layout (`ontop="true"` in `<window>`), restored at the next start

## v1.3.0
Highlights:
+ New UI: a map rail with movable panel cards, notifications (also in the chat), and sunlight and night themes (#40, #62, #68, #72, #102)
+ New panels: ATC (#59), Plots (#60), Energy (#91, #92), Attitude 3D (#89), GPS sky plot (#88), Link status (#71) and Swarm (#43, #96)
+ Recording of microphones and cameras during flights, with a Mark button (#95)
+ Map: Cyberzoo, ENAC and Dutch drone-restriction layers (#86, #90, #100); wind indicator (#48, #94); height and speed next to the aircraft (#67); off-screen aircraft (#74); smooth waypoint drag (#98)
+ Flight strips, settings, flight plan and checklist faster to use with the keyboard and more compact (#39, #45, #46, #47, #53, #64, #66)
+ Alert sounds, and speech without Qt TextToSpeech (#73, #83)
+ Build: Ubuntu 26.04 (#78, #82); `build/pprzgcs` runs without installing (#42); faster builds (#56); install_deps fixes (#101)
+ New build dependencies: `qt6-multimedia-dev` and `libsndfile1-dev` for the recorder (`./build.sh --skip-checks` builds without it); `ffmpeg` recommended to record the cameras. The Debian package now depends on `qt6-qpa-plugins` (#79)

Details:
+ Recorder: microphones and cameras recorded during flights, with a Mark button (#95)
+ Notifications: aircraft messages starting with "Warning:" show as warnings, "Error:" or "Alarm:" as alarms, on the map and in the chat (#102)
+ ATC panel: the bearing and distance can be from any waypoint (click FROM to choose, per aircraft); by default ARP, else HOME
+ ATC panel: the QFE altitude replaced by the GPS height above MSL (hmsl of GPS_INT, GPS_LLA, GPS); a QFE can still be shown by setting the ground pressure as QNH
+ ATC panel: distances in NM (2 decimals) or in m (km from 1000 m), chosen with chips like the altitude reference; a narrow START/RESET TIMER button on two lines, with the time and the distance under each other
+ ATC panel: a timer per aircraft; a running timer keeps counting while another aircraft is selected
+ Video: the size menu and Ctrl + mouse wheel removed (drag the corner of the panel to resize it); right click: Video source... to choose a udp:// or tcp:// source in the GCS (saved, instead of the one of the layout)
+ Energy panel (map rail): energy left in % of Wh from the voltage, the current or else the throttle, and the charge used; pills for the estimator, from simple to complex: V (the voltage alone, or V + ΔV with a sag set by the user), mAh (charge used over the capacity), V − I·R (60 % of the sag of a learned R: mΩ, or mV per % of throttle) and a filter (mAh pulled towards V − I·R); a Battery window for the chemistry (LiPo, LiHV, Li-ion, LiFe), cells, capacity, reserve and ΔV; the discharge curve and the curve under load (orange) with the battery on it, and under it the charge left, the time to the reserve and ΔV, the mAh used or R
+ Attitude 3D panel (map rail): estimated attitude (solid) and setpoint (outline) of the selected aircraft in 3D, with the attitude error, above a compass rose and distant hills; quadrotor, fixedwing or tail-sitter model and the setpoint shown or hidden, per aircraft; drag to turn the view
+ GPS: a button next to the quality shows a sky plot of the satellites (azimuth, elevation) below the bars, in the color of their bar (green used, gray not used, orange no lock); SBAS satellites as an outline (bars and sky plot)
+ Builds on Ubuntu 26.04; extra-cmake-modules no longer needed (icons and desktop files installed with GNUInstallDirs)
+ Map: an aircraft icon that cannot be opened is reported instead of loaded as an empty image
+ Checklist: `optional`, `help` (tooltip) and `remember` attributes, `choice` items and a Reset button
+ On `AIRCRAFT_REBOOT` the aircraft is reloaded (waypoints, settings, checklist), with a notice in the chat
+ Wind indicator and GVF config cleared on `AIRCRAFT_DIE`
+ Airframe: follow `<include>` for the checklist and defines (read-only)
+ Map: position, reference and SRTM moved from the row above the map to the status bar; empty toolbar removed
+ Map: smaller side buttons (48 px) with a tooltip; the lock shows on hover or when locked, and a long press locks (touchscreens)
+ Map: compact wind indicator (compass and wind speed in one pill); only the compass when there is no wind data
+ Flight plan: blocks as full-width rows (touch friendly); the current block is highlighted with its time; tap a block, then Go, to jump
+ Layout: the strips take the height of their content, the rest goes to the flight plan
+ Strip: new layout (name, mode, block and time; then labeled battery, altitude, speed and throttle); status icons only when not ok, with a text; lost links frame the strip in amber or red, a low battery shows the voltage in amber or red
+ Aircraft selection: click a strip to select its aircraft (selected strip framed); the aircraft bar above the panels only shows when the layout has no strips; the first aircraft is selected at start
+ Map: aircraft icons whose color is in a style attribute (e.g. rotorcraft) now take the aircraft color instead of always red
+ Notifications at the top of the map (see-through): messages for 6 s (3 s when busy), low battery and lost links until fixed or dismissed; alarms first, at most three rows, repeats counted (×8), "+N more in the chat"; clicking selects and centers the aircraft. Replaces the battery and link icons next to the aircraft
+ Chat: a row per message with the sender name as a tag in its aircraft color, the time on hover, warnings highlighted, own messages in blue; filter row (All, each aircraft, Server, Mine) with more than one aircraft; message, recipient/log menu and Send on one row
+ Rail panels redesigned: PFD as an attitude indicator with pitch ladder, roll scale, a speed tape (ground speed, airspeed), a height (AGL) tape with the target height and climb, and a heading tape, plus roll/pitch/heading/MSL values; compact chat, cards without extra width or padding; GPS with accuracy, satellites and a quality pill above signal bars per satellite; chat bubbles (received left, sent in blue) and a Send button; link status as a row per link; map layers as a short list with a small thumbnail, a clear title (tile_sources title attribute), an on/off switch and the opacity behind a button
+ Map rail panels (layers, GPS, chat, PFD, link) open as cards with a title bar and a close button; GPS quality as a colored bar and text; commands menu as a card with the aircraft color and section captions
+ Panels: drag a tab (Flight plan, Settings, ...) or a rail button to another tab group, below a group (split), to the bottom of the map or to the rail; the arrangement is restored at start, File > Reset panels goes back to the layout file
+ Layout: Flight plan, Settings, Checklist and Plot as tabs on the right (new <tabs> layout element); a full-height rail with line icons on the left of the map; flat tabs; strips as cards with a thin aircraft-color bar; block names with their waypoints in gray; status bar with Server and the link of the selected aircraft
+ Robustness: an error while handling an incoming message is logged instead of stopping the GCS; an unknown block number (e.g. flight plan of another build) or an unsupported firmware in the PFD no longer stop the GCS
+ Settings: groups with the same name (e.g. System from several modules) are shown as one; compact rows (name, value on the aircraft with unit, send/undo/reset, editor below); a sent value is amber until the aircraft confirms it; search and save on one row, home at the start of the path; the group in search results
+ Checklist: progress bar and count of the required items, open items in amber, aligned rows
+ Style: the default theme is for sunlight; new night theme (night_style.qss), chosen from a list in Settings > General > Style
+ Chat: unread-message bubble on the chat button when an `INFO_MSG` arrives while the chat is closed
+ Start: a style or layout file that is not found no longer stops the GCS: it starts with the default one (with a warning). Settings from before v1.0.6 (full paths, e.g. /usr/share/pprzgcs/default_style.qss) work again: the file is used if it is there, else its name in the user or the app data. A layout file with an error (e.g. truncated) shows the file, the line and the column in a dialog (and in red on the terminal) that starts with the default layout or quits
+ Style: in a drop-down list (e.g. a setting with many values) the item under the mouse is light blue with dark text; it was white on white in the right pane
+ Map: moving a waypoint zoomed in beyond the tiles of a layer (e.g. the satellite under the Cyberzoo) is fluid again: the enlarged tiles are made once, and not updated while a waypoint is dragged

## v1.0.13
+ Add Chat widget for `INFO_MSG`
+ support for GVF bezier curves
+ preflight checks
+ and much more...

## v1.0.9
+ PFD: match map rotation
+ ListContainer popup : fit in the current screen
+ Add GVFViewer widget
+ Add map menu to the menubar, and a map context menu.
+ some bug fixes

## v1.0.8
+ PDF: support rover
+ map: add alarms
+ map: add arrow for drone outside the view

## v1.0.7
+ MiniStrip: AUTO2 button
+ flight plan parsing: handle bad DTD path
+ build system: make speech optional

## v1.0.6
+ Add GCS position
+ Fix flightplan editor bug
+ Fix compatibility with old paparazzi
+ Make deb package on launchpad
+ Fix Intruders update
+ remove PROJ
+ build AppImage on Github

## v1.0.5
+ Rename binary to lower case.
+ Fix bad UTM zone
+ Fix bug in FlightPlanEditor
+ Handle multiple links, and add a LinkStatus widget
+ Add intruders support

## v1.0.4
+ Improve touch
+ MiniStrip: handle bat level icon
+ Plotter: fix zoom with trackpad
+ Add wind and north indicator
+ Add AC tracking mode
+ MiniStrip: Add block time and stage time
+ FlightPlanEditor: add more details to 2nd column

## v1.0.3
+ Add map touch support (zoom and pan)
+ Add map rotation

## v1.0.2
+ Add text to speech
+ Fix strip mode colors
+ Make some setting non-persistant

## v1.0.1
+ Fix some bugs
+ Improve containers
+ Add plotter
+ Add some doc

## v1.0.0

+ Save settings in airframe file (to be improved)
+ Fix some bugs in the map
+ Add shapes
+ Add FlightPlanEditor
+ Better FlighPlanViewer
+ ...

## v1.0/alpha-3

+ handle LTP coordinates
+ refactor singletons away
+ replace pprzlink++ by a pure Qt version
+ reduce external dependencies
+ improve ministrips
+ ...

## v1.0/alpha-2

+ Add Papgets
+ Add "show hidden waypoints" functionnality
+ Fix nav circle flickering
+ Draw dynamic sectors
+ Add segment navigation shape

