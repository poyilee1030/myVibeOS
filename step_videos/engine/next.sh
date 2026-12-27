#!/bin/bash
# commit 做完的一章、開下一章。用法 next.sh step01 step02
cd "$(dirname "$0")/.."; git add . && git commit -qm "教學影片：$1

Co-Authored-By: Claude Opus 5.6 <noreply@anthropic.com>" && git log --oneline -1
bash engine/new.sh $2 | tail -1; bash engine/grids.sh $2; echo
