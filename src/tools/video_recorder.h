#ifndef VIDEO_RECORDER_H
#define VIDEO_RECORDER_H

#include <QObject>
#include <QImage>
#include <QTimer>
#include <QSet>
#include <QMap>

class QProcess;

/// A camera of the settings (video/cameras): a USB camera (its device) or a stream (its URL)
struct CameraConfig {
    QString source;     // /dev/video0, rtsp://..., udp://..., srt://...
    QString name;       // of a USB camera: to find it back when its device changed
    QString label;      // e.g. Pilot view
    bool record = true; // false: only shown in the Video panel
};

/// A USB camera of this computer
struct CameraDevice {
    QString path;       // /dev/video0
    QString name;       // its card name
};

/**
 * Records the cameras of the settings in var/logs/video, with the audio (AudioRecorder starts and
 * stops it), and shows them in the Video panel.
 *
 * An ffmpeg per camera (a USB camera opens only once): the recording, H.264 for a USB camera
 * (copied as it comes for a stream), a new file every few minutes, named by its local start time
 * (YY_MM_DD__HH_MM_SS__video__<label>.mkv, readable after a crash); and small JPEG frames for the
 * Video panel. ffmpeg runs while recording, or while a panel shows the camera.
 *
 * The tags of each file (ffprobe -show_format):
 * - creation_time (Matroska DateUTC): UTC, in µs, when ffmpeg opened the file, at its first packet:
 *   its start. Late by the delay of the H.264 encoder for a USB camera (~20 ms for the first file of
 *   a run, ~0.4 s for the next ones), by ~0.1 s for a stream. Not file start + duration of the previous
 *   file: frames are lost when ffmpeg was held up, and the next file starts after them
 * - RUN: the same for the files of one ffmpeg (the unix time it was started: an id, not a file start)
 * - TITLE and CAMERA: the camera label; RECORDER: as the audio files (audio/name, else the computer);
 *   SOURCE: the device or the stream URL (without user, password or token); DEVICE: the name of a USB
 *   camera (when known); SOFTWARE: PprzGCS; COMMENT: recorder=.. camera=.. source=.. run=.. (with the
 *   label as in the file name, as for the audio files)
 */
class VideoRecorder : public QObject
{
    Q_OBJECT
public:
    static VideoRecorder* get();

    /// the cameras of a profile (see activeProfile())
    static QList<CameraConfig> cameraConfigs(QString profile);
    static void saveCameraConfigs(QList<CameraConfig> cameras, QString profile);
    /// the USB cameras of this computer (their capture devices)
    static QList<CameraDevice> devices();

    /// with the microphones (AudioRecorder): the cameras ticked Record in the settings
    void setRecording(bool recording);
    /// being recorded now
    bool isRecorded(QString label);
    /// recorded with the microphones (the Record checkbox of the settings), changed from the Video panel too
    bool recordTicked(QString label);
    void setRecordTicked(QString label, bool on);
    /// the labels of the cameras (for the Video panel)
    QStringList labels();
    /// the cameras being recorded (empty when not recording)
    QStringList recordedLabels();
    /// the source of a camera (empty if there is no such camera)
    QString source(QString label);
    /// a JPEG stream of the video pipeline (udp://, tcp://): the Video panel can read it itself
    static bool isJpegStream(QString source) {return source.startsWith("udp://") || source.startsWith("tcp://");}
    /// a panel shows it (ffmpeg runs) or not anymore
    void addViewer(QString label);
    void removeViewer(QString label);

    /// for the status: the cameras that do not work (label: why), and the files written
    QStringList problems();
    QStringList files();

signals:
    void frame(QString label, QImage image);
    void camerasChanged();
    /// the recording starts or stops: before the cameras do (a panel reading a stream itself lets it go)
    void recordingChanged(bool recording);

private:
    explicit VideoRecorder(QObject* parent = nullptr);
    ~VideoRecorder();

    struct Camera {
        CameraConfig config;
        QProcess* process = nullptr;
        bool writing = false;       // the process records (else only the preview)
        QByteArray buffer;
        QString error;
        QSet<QString> logged;       // the errors printed (each once, not again at every retry)
        QString file_pattern;
        qint64 started = 0;         // ms
        qint64 last_frame = 0;      // ms
        int viewers = 0;
    };

    void loadSettings();
    bool isRecorded(Camera* c);
    void update(Camera* c);
    void startProcess(Camera* c);
    /// asked: already sent its SIGTERM (only waited for)
    void stopProcess(Camera* c, bool asked = false);
    void readFrames(Camera* c);
    QString sourcePath(const CameraConfig& c);

    QList<Camera*> cameras;
    bool recording = false;
    QString folder;
    int chunk_minutes = 10;
    QTimer retry_timer;
};

#endif // VIDEO_RECORDER_H
