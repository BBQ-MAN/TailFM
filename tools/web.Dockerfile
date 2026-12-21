# 브라우저 에뮬레이터(--web) 빌드용 컨테이너: Emscripten + 글꼴 변환에 필요한 Pillow(raqm)
FROM emscripten/emsdk:latest
RUN apt-get update && apt-get install -y --no-install-recommends python3-pil python3-fonttools libraqm0 libfribidi0 && apt-get clean
