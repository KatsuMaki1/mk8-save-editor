#!/bin/sh
# renders every screen of the PC build to build-pc/shots
cd "$(dirname "$0")/.." && mkdir -p build-pc/shots && S=build-pc/shots && export MK8_ROOT=build-pc/root
(PATH=/c/msys64/mingw64/bin:$PATH; ./build-pc/mk8se $S/0.bmp a $S/1.bmp r $S/2.bmp r $S/3.bmp r $S/4.bmp rr $S/5.bmp r $S/6.bmp r $S/7.bmp rr $S/8.bmp)
python - <<'P'
from PIL import Image
for k in range(3):
    s = Image.new('RGB', (1280, 2160))
    for j in range(3): s.paste(Image.open(f'build-pc/shots/{k*3+j}.bmp').convert('RGB'), (0, 720 * j))
    s.save(f'build-pc/shots/s{k}.png')
P
