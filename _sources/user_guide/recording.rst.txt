.. user_guide recording

.. _recording:

Recording
=========

PprzGCS can record the microphones of the crew (e.g. the pilot and the safety pilot) and cameras (USB cameras
or network streams, e.g. the cameras of the Cyberzoo) during the flights. The files go next to the flight logs,
for the transcription, the logbook and reviewing a flight later. A *Mark* button marks a moment to find back
in the log, the audio and the video.

.. contents::
   :local:
   :depth: 1


Quick start
-----------

1. *File > Edit Settings > Devices*: add your microphones and cameras (or pick a profile that has them, e.g.
   ``cyberzoo``), give each microphone channel and camera a label.
2. *File > Edit Settings > Recording*: check *Record the microphones and cameras*.
3. Start the recording from the recorder in the status bar (click it, *Start*) or with the button in the corner of
   the :ref:`Video panel <widget_video>`. Or let it start by itself: run ``pprzgcs --record`` (e.g. in the
   flight session of the Paparazzi Center), then it records while an aircraft is connected.
4. The files are in ``var/logs/audio`` and ``var/logs/video`` of your Paparazzi.


Requirements
------------

+ Building: ``qt6-multimedia-dev`` and ``libsndfile1-dev`` (``./install_deps.sh build`` installs them). Without
  them PprzGCS is built without the recorder, and the Recording tab says so.
+ Cameras: ``ffmpeg`` (``sudo apt install ffmpeg``; recommended by the Debian package). ffmpeg records the camera
  and gives the frames to the Video panel.
+ The Mark button and the Ivy messages of the recorder (``LOG_MARK``, ``RECORD_STATUS``, ``RECORD_CMD``) need a
  Paparazzi whose ``messages.xml`` has them; without them the recorder still records, without the Mark button.


Profiles: the devices of a place
--------------------------------

*File > Edit Settings > Devices*. A profile holds the devices of a place (e.g. ``cyberzoo``, ``field``) on this
computer: its microphones, its cameras and the output of the alert sounds (e.g. an intercom for the whole crew).
*New...* starts a profile as a copy of the one shown; *Rename...* and *Delete* change it.

+ ``pprzgcs --profile NAME`` uses that profile for this run, e.g. ``--profile cyberzoo`` in the sessions of the
  Paparazzi Center for the Cyberzoo. Without it, or when this computer has no profile of that name, the *Default*
  profile is used. The line under the profiles says which one this run uses.
+ The profile shown when saving the settings becomes the one of this run, without a restart (its cameras show in
  the Video panel at once).
+ Some profiles come with PprzGCS (``data/default_profiles.xml``), e.g. ``cyberzoo`` with its *Top view* and *ISO
  view* cameras. Each is added once to the settings, then edited, renamed or deleted like the others (a deleted
  one is not added again).
+ The Recording tab (below) is the same for all profiles.

Microphones
^^^^^^^^^^^

Per microphone: the device, a label per channel and a *Record* checkbox. A receiver with one channel per
transmitter (e.g. a DJI Mic receiver: one pilot on the left channel, the other on the right) gets a label per
pilot, e.g. ``Pilot`` and ``Safety pilot``. The level of each channel is shown live, to test it. A microphone that
is not plugged in stays in the list (as not connected) and is recorded when it is back.

Cameras
^^^^^^^

Per camera: a USB camera of this computer or the URL of a stream, a label and a *Record* checkbox. A USB camera
is found back by its name when it gets another ``/dev/video`` device (another USB port). Streams:

+ ``rtsp://user:password@host/path``: an IP camera (e.g. the Cyberzoo cameras), read over TCP
+ ``srt://...``, ``http://...``, or anything else ffmpeg reads
+ ``udp://:5600`` and ``tcp://127.0.0.1:5601``: the JPEG frames of a GStreamer pipeline (e.g. from the Paparazzi
  Center), see the :ref:`Video panel <widget_video>`

The cameras of the profile show in the Video panel, a tab each, also when they are not recorded.


Settings of the recording
-------------------------

*File > Edit Settings > Recording*, the same for all profiles:

+ *Record the microphones and cameras*: the recorder of this GCS; off, it never records (the status bar still shows
  the recorders of other GCSs).
+ *With --record, record*: *While an aircraft is connected* (default) or *From the start, until PprzGCS closes*,
  see below.
+ *Audio format*: Opus (speech, about 11 MB per channel and hour) or FLAC (lossless, about 15 times larger).
+ *New file every (minutes)*: for the audio and the video (default 10); a crash or a power loss then loses only
  the last seconds.
+ *Audio folder*, *Video folder*: empty for ``var/logs/audio`` and ``var/logs/video``.
+ *Recorder name*: empty for the name of the computer. Shown in the status bar of the other GCSs, which can start
  and stop this recorder, and written in the files.

*File > Edit Settings > General > Mark key*: the key of the Mark button (``F9`` by default; a function key also
works while typing in a text field).


Starting and stopping
---------------------

+ **By hand**: click the recorder in the status bar (*Start* / *Stop*), or the button in the corner of the Video
  panel. This works from any GCS on the Ivy bus: the status bar shows the recorders of the other GCSs too.
+ **With** ``pprzgcs --record``: the recorder starts by itself, e.g. in the flight sessions of the Paparazzi Center
  (add ``--record`` to the GCS of the session; not in the simulation sessions).

  - *While an aircraft is connected* (default): started when the telemetry of an aircraft comes in, stopped when no
    aircraft has sent telemetry for 5 minutes (a short loss of the link does not stop it), or when the server has
    not answered for 30 s (e.g. its session stopped). Stopped by hand: not again until the aircraft are gone.
  - *From the start*: from the start of PprzGCS until it closes.
  - ``--record audio`` or ``--record video`` record only the microphones or only the cameras, for this run.

+ The files are closed when PprzGCS closes, also when the Paparazzi Center stops it (``SIGTERM``) or with Ctrl+C.
  After a crash during a recording, the next PprzGCS starts recording again.
+ Never while editing flight plans (``pprzgcs -f``).
+ Another program can start and stop the recorders with the Ivy message ``RECORD_CMD``.

The status bar
^^^^^^^^^^^^^^

Each recorder on the bus shows in the status bar once it has reported: a red dot and the time since it started
while recording, the level of each microphone channel, and warnings: a microphone not connected, a channel without
signal, a camera without video, a recorder that stopped reporting. Click it for the details (the files being
written), *Start* / *Stop*, and the settings.


Marks
-----

The *Mark* button in the status bar (or its key, ``F9`` by default) sends a ``LOG_MARK``: the time, the name of the
GCS and the selected aircraft. The server logs it with the flight, and it shows in the Messages, to find this
moment back in the flight log, the audio, the video and the transcript (e.g. "look at this landing later").


.. _recording_files:

The files
---------

A file per microphone and per camera, a new one every few minutes (*New file every*), named by the local time
it was started:

+ ``var/logs/audio/YY_MM_DD__HH_MM_SS__audio__<labels>.opus`` (or ``.flac``), e.g.
  ``26_12_02__14_10_56__audio__Pilot+Safety_pilot.opus``: one channel per label
+ ``var/logs/video/YY_MM_DD__HH_MM_SS__video__<label>.mkv``, e.g.
  ``26_12_02__14_10_56__video__Top_view.mkv``: Matroska, a USB camera in H.264, a stream as it comes (no
  re-encoding); about 0.5 to 1.5 GB per camera and hour. It plays in VLC and most video players.

The files are written as they come: after a crash or a power loss, the file being written is readable up to that
moment (without its duration).

Their metadata (e.g. ``ffprobe -show_format FILE``) says when they start, and from which device and recorder:

Audio
   ``COMMENT``: ``start_unix_time=<UTC time of the first sample, s> recorder=<name> device=<microphone>
   channels=<label;label>``, ``DATE`` (the start, ISO 8601 UTC), ``TITLE`` (the labels), ``SOFTWARE`` PprzGCS.

Video
   ``creation_time`` (Matroska *DateUTC*): the UTC start of this file, set as ffmpeg opens it (a few hundred ms
   late for a USB camera because of the encoder, about 0.1 s for a stream). ``TITLE`` and ``CAMERA``: the label;
   ``RECORDER``; ``SOURCE``: the device or the stream URL, without user, password or token; ``DEVICE``: the name
   of a USB camera; ``RUN``: the same for the files of one recording (an id, not a time); ``SOFTWARE`` PprzGCS; and
   a ``COMMENT`` ``recorder=... camera=... source=... run=...``.

   Take the start of each file from its own ``creation_time``, not from the previous file and its duration: when
   ffmpeg is held up, frames are lost between two files.

With the flight logs
^^^^^^^^^^^^^^^^^^^^

The ``.log`` of the server has the UNIX time it started (``<configuration time_of_day="...">``), each line of the
``.data`` the seconds since then. So a moment at ``t`` s in a video file is at
``creation_time + t - time_of_day`` in the ``.data`` (and similarly for the audio with ``start_unix_time``). With
the server and the recorder on the same computer they line up to a few tenths of a second; the camera itself adds
its latency (often 0.2 to 1 s for an IP camera: the image is older than its time), the link adds that of the
telemetry. On different computers, their clocks must be synchronized (NTP).


Ivy messages
------------

``RECORD_STATUS`` (about once per second, by each recorder)
   ``recorder``, ``state`` (IDLE, RECORDING, ERROR), ``unix_time`` (start of the recording), ``labels`` and
   ``levels`` (dBFS) of the microphone channels, ``cameras`` recorded, ``files`` being written (relative to
   ``var/logs``), ``info`` (errors and warnings).

``RECORD_CMD``
   ``recorder`` (empty: all) and ``command`` (STOP, START).

``LOG_MARK``
   ``unix_time``, ``source`` (the GCS), ``ac_id`` (the selected aircraft), ``text``.
