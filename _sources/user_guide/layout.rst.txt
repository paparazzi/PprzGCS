.. developer_guide index_developer

Layout
======

The layout of the GCS can be heavily customized by providing a layout file.

.. admonition:: Where is this file?

    The default layout file is in the app directory (*File -> Open app directory*) and is named ``default_layout.xml``. 
    
    It can be changed in the app settings: *File -> Edit settings -> General -> Layout*.
    
General Layout
--------------

The layout file is an XML file with the root tag ``gcsconf``. Its ``window`` elements are the windows of the GCS: the
first one is the main window, the others are windows next to it (see `Several screens`_). Each has one child:
``rows``, ``columns``, ``tabs`` or ``widget``. The main window has a ``width`` and a ``height``.

.. note::

    Layout files of PprzGCS 1.3 and before have a ``layout`` element for the main window: it is read as a ``window``.

The widgets can be organized in ``columns`` or ``rows`` recursively. This will create the needed layout with splitters between each widget (so they can be resized).

Widgets are instanciated with the ``widget`` tag. The ``name`` attribute define which widget is instanciated.

.. note::

    ``columns``, ``rows`` and ``widget`` can have a ``size`` attribute. This is a hint that may be overrided by widgets policies.
    

This example of layout features a map on the left, with *strips* and *commands* widgets at its right, organized in rows.

.. code-block:: xml

    <window width="1000" height="800">
      <columns>
        <widget name="map2d" size="800"/>
        <rows>
            <widget name="strips" container="list"/>
            <widget name="commands" icon="nav.svg"/>
        </rows>
      </columns>
    </window>


.. figure:: layout_example.png
   :alt: layout rendering

   This is how this layout renders.
   

.. _layout_tabs:

Tabs
----

Widgets can be grouped as tabs:

.. code-block:: xml

    <rows>
        <tabs id="strips_tabs" bar="auto">
            <widget name="strips" title="Strips" container="list"/>
        </tabs>
        <tabs>
            <widget name="flightplan" title="Flight plan"/>
            <widget name="settings" title="Settings"/>
        </tabs>
    </rows>

The tabs, and the buttons on the left of the map, can be dragged: to another group of tabs, below a group (a new
group), to the bottom of the map, or to the map rail. The arrangement is restored at the next start;
*File > Reset panels* goes back to the layout file. A widget outside ``tabs`` (e.g. the strips as a ``widget`` of
``rows``) stays where it is: in a tab group of its own, like the strips above, it can be moved too. In a group of
their own the strips take the height of their content, the rest goes to the widgets below.

``bar="auto"`` hides the tab bar above its panels while one is alone in a group, also in a group or a window it was
moved to (the bar shows when another panel is dropped in): the panel is then moved with its right click menu.

The right click menu of a tab, of a button of the rail or of a panel without a tab bar moves the panel as dragging it
does: *Move to* the map rail, the bottom of the map or another group (also an empty one, named after the panels the
layout file has there), *Open in a new window* or *Back to the main window*.

Give the groups an ``id``: the panels moved by the user are saved per group, and the groups without one are numbered
in their order in the file (adding one before them would give them other numbers).

Several screens
---------------

Drop a tab or a rail button outside the GCS (or right click it: *Open in a new window*) and the panel gets a window
of its own, e.g. for the video or the PFD on another screen. More panels can be dropped in that window, and it can be
split like the other groups of tabs. Closing it (or *Back to the main window* on its tab) puts its panels back where
the layout file has them.

*F11* (or *Full screen* in the right click menu of a tab) shows a window full screen on its screen, e.g. the video or
the PFD on a screen of its own, and back as it was. This works for the main window too.
*Always on top* (in the same menu, in a window other than the main one) keeps that window above the others, e.g. the
PFD over another application; it is restored at the next start.

The windows, and the main window, open again on the same screen, at the same place and size (or maximized) at the
next start, per layout file. When that screen is not connected, they open on the main screen, and go back to their
screen when it is plugged in (also while the GCS runs). A monitor unplugged while the GCS runs: its windows go to the
main screen, and back when it is plugged in again.

To see where the windows go, and the names of the screens: ``QT_LOGGING_RULES="windows.debug=true" pprzgcs``.

The layout file can also have windows of its own: the ``window`` elements after the main one.
``multi_screen_layout.xml`` (in *File > Edit settings > General > Layout*) is an example, with the video above the PFD
maximized on the second screen:

.. code-block:: xml

    <gcsconf>
      <window width="1600" height="1000">
        <columns>
          ...
        </columns>
      </window>
      <window id="screen2" title="Video and PFD" screen="1" maximized="true">
        <rows>
          <tabs id="screen2_video" bar="auto">
            <widget name="video" title="Video"/>
          </tabs>
          <tabs id="screen2_pfd" bar="auto">
            <widget name="PFD" title="PFD"/>
          </tabs>
        </rows>
      </window>
    </gcsconf>

Like the main window, such a ``window`` has one child: ``rows``, ``columns``, ``tabs`` or ``widget``. Its attributes:

- ``id``: saves where the user moved it (by default its number in the file). Give its ``tabs`` an ``id`` too, so
  panels moved there are found again when windows are added to the file.
- ``title``: in its title bar and in *File > Windows* (by default its id).
- ``screen``: the name of the screen (``HDMI-1``, ``DP-2``, ... as listed by ``xrandr``), or its number (``0`` is
  the first one). When it is not connected the window opens on the main screen, and the names of the screens are
  printed in the terminal. By default the main screen.
- ``width``, ``height`` (800 x 600 by default), and ``x``, ``y`` on its screen (centered by default).
- ``maximized`` or ``fullscreen``: ``true``.
- ``ontop``: ``true`` keeps it above the other windows (*Always on top*).

Panels can be dragged to and from these windows like the other tab groups. A panel the layout file puts somewhere
else (e.g. in a window added to the file) goes there, also when the user had moved it. Once the user moves or resizes
a window, it opens there at the next start; *File > Reset panels* puts it back where the layout file has it. Closing one hides
it: *File > Windows* shows it again.

.. note::
    On Wayland the windows cannot place themselves: the compositor chooses where they open (a ``fullscreen``
    window does go to its screen). To have them back on their screen, start the GCS under XWayland:
    ``QT_QPA_PLATFORM=xcb pprzgcs``.


Containers
----------

Some widgets such as the map handle all aircrafts at once, but some other only handle one aircraft.
They are then instanciated for each aircrafts, and placed together in a *container*.
This is configured by the ``container`` attribute, which can take two values:

+ **list** : This place the widget instances in a vertical list, with a color rectangle next to the corresponding widget.
+ **stack** : this place the widget instances in a "tab like" fashion. This is the default choice.

You can see how it renders on the example above.


Configure
---------

Some widgets can have a ``configure`` tag. The syntax of this tag is widget dependant.


Map
___

The ``map2d`` widget features two columns at the left and right where buttons can be placed. These buttons open a widget next to it, over the map.

The ``configure`` node must contains two children: ``columnLeft`` and ``columnRight``.
Those nodes contains ``widget`` nodes, with an additionnal attribute ``icon`` which specify the icon of the button.

.. note::
	
	Icons must be in the ``pictures`` directory of the app or user directory.

An example of *configure* node for this widget:

.. code-block:: xml

	<configure>
		<columnLeft>
		    <widget name="layers" icon="map_layers_normal.svg"/>
		    <widget name="commands" icon="nav.svg"/>
		    <widget name="gps_classic_viewer" icon="gps.svg"/>
		</columnLeft>
		<columnRight>
		    <widget name="PFD" icon="pfd.svg"/>
		    <widget name="settings" icon="settings.svg"/>
		    <widget name="flight_planV2" icon="flight_plan.svg"/>
		</columnRight>
	</configure>


.. figure:: map2d_configure.png
   :alt: map2d configure rendering

   Configuration rendering, with the PFD widget opened

By default, opening a widget hide the other widgets in the same column. Widgets can be *locked* by clicking on the lock icon, at the top right of each button.

.. note::

	Widgets in the map can also be configured!


.. _layout_plotter:

Plotter
_______

The ``plotter`` widget can be configured with the needed plots at startup.

The ``configure`` node contains ``plot`` nodes, with the mandatory attribute ``name`` describing the data to be plotted.

The name is contructed as follow: ``<class>:<message>:<field>``.

+ **class**: message class (*ground* or *telemetry*).
+ **message**: message name
+ **field**: name of the field to be plotted

Optionnal attributes ``min`` and ``max`` can be added to configure the scale of the plot.

.. code-block:: xml

	<configure>
		<plot name="ground:FLIGHT_PARAM:roll"/>
		<plot name="ground:FLIGHT_PARAM:alt" min="0" max ="500"/>
		<plot name="ground:FLIGHT_PARAM:climb" min="-3" max ="3"/>
	</configure>
	


