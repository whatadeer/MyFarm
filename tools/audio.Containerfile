# Tiny image for tools/prep_audio.py: Python + numpy + soundfile (libsndfile
# with Vorbis, to read Kenney's .ogg clips). Keeps the host free of audio
# libraries; see the usage block at the top of tools/prep_audio.py.
#
#   podman build -t myfarm-audio -f tools/audio.Containerfile tools
FROM docker.io/library/python:3.12-slim
RUN pip install --no-cache-dir numpy==2.1.3 soundfile==0.12.1
WORKDIR /project
