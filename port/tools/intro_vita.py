#!/usr/bin/env python3
"""The PopCap intro movie for the Vita's hardware decoder: the player's own intro.wmv -> intro_vita.mp4 (H.264 960x544, AAC).

Run on the player's machine on their own copy of the game; the output is converted game data: it goes next to main.rsb on
the Vita (ux0:data/bejeweled3/game_root/), never into a repo or the VPK. Needs ffmpeg. The picture is made exactly the Vita's
960x544 screen, so it is shown one to one. Nothing is added to the movie: same pictures, same sound.
usage: intro_vita.py <intro.wmv> <out intro_vita.mp4>"""
import subprocess, sys

if len(sys.argv) != 3:
    sys.exit(__doc__)
subprocess.run(['ffmpeg', '-v', 'error', '-y', '-i', sys.argv[1], '-map', '0:v:0', '-map', '0:a:0', '-map_metadata', '-1',
                '-vf', 'scale=960:544:flags=lanczos,setsar=1', '-c:v', 'libx264', '-profile:v', 'high', '-level', '3.1', '-pix_fmt', 'yuv420p', '-preset', 'slow', '-crf', '18',
                '-maxrate', '4M', '-bufsize', '4M', '-refs', '3', '-bf', '2', '-g', '30', '-r', '30',
                '-c:a', 'aac', '-b:a', '160k', '-ar', '48000', '-ac', '2', '-movflags', '+faststart', sys.argv[2]], check=True)
