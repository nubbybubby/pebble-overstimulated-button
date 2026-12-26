audio was converted with this command:

```
ffmpeg -i overstimulatedbutton.mp3 -ar 16000 -ac 1 -acodec pcm_s8 -f s8 overstimulated.raw
```
