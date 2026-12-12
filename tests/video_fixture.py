import pathlib
import subprocess
import sys
import tempfile

with tempfile.TemporaryDirectory(prefix="cressida-video-") as directory:
    root = pathlib.Path(directory)
    clip = root / "clip.mp4"
    stream = root / "stream.mp4"
    webm = root / "silent.webm"
    ffmpeg, player = sys.argv[1:3]
    audio = ["-f", "lavfi", "-i", "sine=frequency=440:duration=3"]
    h264 = ["-c:v", "libx264", "-preset", "ultrafast", "-pix_fmt", "yuv420p", "-threads", "1"]

    def generate(video, options, path):
        subprocess.run([
            ffmpeg, "-v", "error", "-nostdin", "-f", "lavfi", "-i", video,
            *options, "-y", str(path),
        ], check=True, timeout=20)

    generate("color=red:size=1280x720:rate=15:duration=3,drawbox=x=0:y=ih/2:w=iw:h=ih/2:color=blue:t=fill",
             [*audio, *h264, "-c:a", "aac", "-movflags", "+faststart"], clip)
    generate("testsrc2=size=480x270:rate=20:duration=8",
             ["-f", "lavfi", "-i", "sine=frequency=660:duration=8", *h264, "-g", "20",
              "-c:a", "aac", "-movflags", "+faststart"], stream)
    generate("testsrc2=size=160x90:rate=15:duration=0.5", ["-c:v", "libvpx", "-threads", "1"], webm)

    arguments = [str(clip), str(stream), str(webm)]
    if len(sys.argv) > 3:
        fixture = pathlib.Path(__file__).with_name("voice_audio_fixture.py")
        command = [sys.executable, str(fixture), player, sys.argv[3], *arguments, "--pulse"]
    else:
        command = [player, *arguments]
    subprocess.run(command, check=True, timeout=34)
