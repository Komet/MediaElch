# MediaInfo test fixture

`streams.mkv` contains only synthetic black video, silence, and the subtitle in
subtitles.srt.  It is a 200ms MPEG-2 video (32x24, progressive, 4:3) with English
AC-3 stereo, German FLAC stereo, and French SubRip subtitles.
`libmediainfo` must be installed.

To regenerate from the repository root (FFmpeg is only needed for regeneration):

```sh
ffmpeg -f lavfi -i 'color=c=black:s=32x24:r=25:d=0.2' \
  -f lavfi -i 'anullsrc=r=48000:cl=stereo' \
  -i test/resources/media/subtitles.srt \
  -map 0:v -map 1:a -map 1:a -map 2:s -t 0.2 \
  -c:v mpeg2video -c:a:0 ac3 -b:a:0 32k -c:a:1 flac -c:s srt \
  -metadata:s:a:0 language=eng -metadata:s:a:1 language=deu \
  -metadata:s:s:0 language=fra -y test/resources/media/streams.mkv
```
