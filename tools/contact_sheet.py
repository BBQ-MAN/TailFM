#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""스크린샷 여러 장을 한 장으로 이어 붙인다(눈으로 확인용): contact_sheet.py OUT.png A.png B.png ..."""
import sys
from PIL import Image
out, files = sys.argv[1], sys.argv[2:]
ims = [Image.open(f).convert("RGB") for f in files]
cols = min(len(ims), 4)
rows = (len(ims) + cols - 1) // cols
w, h = ims[0].size
sheet = Image.new("RGB", (cols * (w + 4), rows * (h + 4)), (60, 60, 60))
for i, im in enumerate(ims):
    sheet.paste(im, ((i % cols) * (w + 4), (i // cols) * (h + 4)))
sheet.save(out)
