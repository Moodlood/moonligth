@echo off
echo =======================================
echo Building Moonlight Release Package...
echo =======================================

cd build
call .\build.bat
if %ERRORLEVEL% neq 0 (
    echo [ERROR] Build failed!
    exit /b %ERRORLEVEL%
)
cd ..

echo.
echo [1/3] Creating deployment folder...
if exist deploy rmdir /s /q deploy
mkdir deploy
mkdir deploy\models
mkdir deploy\plugins
mkdir deploy\scripts

echo [2/3] Copying application and configs...
copy build\moonlight.exe deploy\ >nul
copy gestures.json deploy\ >nul
copy config.json deploy\ >nul
copy plugin.lua deploy\ >nul
copy plugins\* deploy\plugins\ >nul
copy scripts\* deploy\scripts\ >nul
if exist models\ggml-tiny.en.bin copy models\ggml-tiny.en.bin deploy\models\ >nul
if exist models\smollm-135m.gguf copy models\smollm-135m.gguf deploy\models\ >nul
xcopy "C:\msys64\ucrt64\share\tessdata" "deploy\tessdata" /I /Y /Q >nul

echo [3/3] Copying AI, Vision dependencies, and Runtime DLLs...
copy "mediapipe_cmake\build\libvision_hand_landmarker.dll" "deploy\" >nul
copy "mediapipe_cmake\hand_landmarker.task" "deploy\" >nul
xcopy "mediapipe_cmake\hand_detector\models" "deploy\mediapipe_models\hand_detector\models" /I /Y /S /Q >nul
xcopy "mediapipe_cmake\hand_landmarker\models" "deploy\mediapipe_models\hand_landmarker\models" /I /Y /S /Q >nul
copy "C:\msys64\ucrt64\bin\libsqlite3-0.dll" "deploy\" >nul
copy "C:\msys64\ucrt64\bin\lua54.dll" "deploy\" >nul
copy "C:\msys64\ucrt64\bin\libwinpthread-1.dll" "deploy\" >nul
copy "C:\msys64\ucrt64\bin\libstdc++-6.dll" "deploy\" >nul
copy "C:\msys64\ucrt64\bin\libgcc_s_seh-1.dll" "deploy\" >nul
copy "C:\msys64\ucrt64\bin\libgomp-1.dll" "deploy\" >nul
copy "opencv_lite\build\bin\*.dll" "deploy\" >nul
copy "opencv_lite\build\lib\*.dll" "deploy\" >nul
copy "C:\msys64\ucrt64\bin\libtesseract*.dll" "deploy\" >nul
copy "C:\msys64\ucrt64\bin\liblept*.dll" "deploy\" >nul
copy "C:\msys64\ucrt64\bin\libjpeg*.dll" "deploy\" >nul
copy "C:\msys64\ucrt64\bin\libpng*.dll" "deploy\" >nul
copy "C:\msys64\ucrt64\bin\libtiff*.dll" "deploy\" >nul
copy "C:\msys64\ucrt64\bin\libwebp*.dll" "deploy\" >nul
copy "C:\msys64\ucrt64\bin\libcurl*.dll" "deploy\" >nul
copy "C:\msys64\ucrt64\bin\zlib1.dll" "deploy\" >nul
copy "C:\msys64\ucrt64\bin\liblzma*.dll" "deploy\" >nul
copy "C:\msys64\ucrt64\bin\libcrypto*.dll" "deploy\" >nul
copy "C:\msys64\ucrt64\bin\libssl*.dll" "deploy\" >nul
copy "C:\msys64\ucrt64\bin\libarchive*.dll" "deploy\" >nul
copy "C:\msys64\ucrt64\bin\libbz2*.dll" "deploy\" >nul
copy "C:\msys64\ucrt64\bin\libb2*.dll" "deploy\" >nul
copy "C:\msys64\ucrt64\bin\libzstd*.dll" "deploy\" >nul
copy "C:\msys64\ucrt64\bin\liblz4*.dll" "deploy\" >nul
copy "C:\msys64\ucrt64\bin\libiconv*.dll" "deploy\" >nul
copy "C:\msys64\ucrt64\bin\libintl*.dll" "deploy\" >nul
copy "C:\msys64\ucrt64\bin\libbrotli*.dll" "deploy\" >nul
copy "C:\msys64\ucrt64\bin\libnghttp2*.dll" "deploy\" >nul
copy "C:\msys64\ucrt64\bin\libnghttp3*.dll" "deploy\" >nul
copy "C:\msys64\ucrt64\bin\libngtcp2*.dll" "deploy\" >nul
copy "C:\msys64\ucrt64\bin\libidn2*.dll" "deploy\" >nul
copy "C:\msys64\ucrt64\bin\libssh2*.dll" "deploy\" >nul
copy "C:\msys64\ucrt64\bin\libunistring*.dll" "deploy\" >nul
copy "C:\msys64\ucrt64\bin\libpsl*.dll" "deploy\" >nul
copy "C:\msys64\ucrt64\bin\libexpat*.dll" "deploy\" >nul
copy "C:\msys64\ucrt64\bin\libgif*.dll" "deploy\" >nul
copy "C:\msys64\ucrt64\bin\libopenjp2*.dll" "deploy\" >nul
copy "C:\msys64\ucrt64\bin\libwebpmux*.dll" "deploy\" >nul
copy "C:\msys64\ucrt64\bin\libdeflate*.dll" "deploy\" >nul
copy "C:\msys64\ucrt64\bin\libjbig*.dll" "deploy\" >nul
copy "C:\msys64\ucrt64\bin\libLerc*.dll" "deploy\" >nul
copy "C:\msys64\ucrt64\bin\libsharpyuv*.dll" "deploy\" >nul

echo.
echo =======================================
echo Deployment package ready in deploy\
echo =======================================
