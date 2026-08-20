@echo off
set PATH=C:\msys64\ucrt64\bin;C:\msys64\usr\bin;%PATH%
cd mediapipe_cmake\build
cmake -G Ninja -DOpenCV_DIR="%cd%\..\..\opencv_lite\build" ..
ninja vision_hand_landmarker
