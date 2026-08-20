#include "OcrEngine.h"
#include <windows.h>
#include <iostream>
#include <tesseract/baseapi.h>
#include <leptonica/allheaders.h>

namespace moonlight {
namespace ocr {

class OcrEngine::Impl {
public:
    tesseract::TessBaseAPI* tess;
    bool initialized = false;

    Impl() {
        tess = new tesseract::TessBaseAPI();
    }
    ~Impl() {
        tess->End();
        delete tess;
    }
};

OcrEngine::OcrEngine() {
    pImpl = new Impl();
}

OcrEngine::~OcrEngine() {
    delete pImpl;
}

bool OcrEngine::initialize() {
    // Initialize tesseract with English language, looking in local "tessdata" folder
    if (pImpl->tess->Init("tessdata", "eng")) {
        std::cerr << "[OCR] Could not initialize tesseract. Make sure tessdata/eng.traineddata exists." << std::endl;
        return false;
    }
    pImpl->initialized = true;
    std::cout << "[OCR] Initialized successfully." << std::endl;
    return true;
}

std::string OcrEngine::captureAndRecognize(int x, int y, int width, int height) {
    if (!pImpl->initialized) return "";

    HDC hScreenDC = GetDC(NULL);
    HDC hMemoryDC = CreateCompatibleDC(hScreenDC);
    HBITMAP hBitmap = CreateCompatibleBitmap(hScreenDC, width, height);
    HBITMAP hOldBitmap = (HBITMAP)SelectObject(hMemoryDC, hBitmap);

    BitBlt(hMemoryDC, 0, 0, width, height, hScreenDC, x, y, SRCCOPY);
    SelectObject(hMemoryDC, hOldBitmap);

    BITMAP bmpScreen;
    GetObject(hBitmap, sizeof(BITMAP), &bmpScreen);

    BITMAPINFOHEADER bi;
    bi.biSize = sizeof(BITMAPINFOHEADER);
    bi.biWidth = bmpScreen.bmWidth;
    bi.biHeight = -bmpScreen.bmHeight; // negative for top-down
    bi.biPlanes = 1;
    bi.biBitCount = 32;
    bi.biCompression = BI_RGB;
    bi.biSizeImage = 0;
    bi.biXPelsPerMeter = 0;
    bi.biYPelsPerMeter = 0;
    bi.biClrUsed = 0;
    bi.biClrImportant = 0;

    DWORD dwBmpSize = ((bmpScreen.bmWidth * bi.biBitCount + 31) / 32) * 4 * bmpScreen.bmHeight;
    HANDLE hDIB = GlobalAlloc(GHND, dwBmpSize); 
    char *lpbitmap = (char *)GlobalLock(hDIB);

    GetDIBits(hScreenDC, hBitmap, 0, (UINT)bmpScreen.bmHeight, lpbitmap, (BITMAPINFO *)&bi, DIB_RGB_COLORS);

    // Pass image to tesseract
    pImpl->tess->SetImage((unsigned char*)lpbitmap, bmpScreen.bmWidth, bmpScreen.bmHeight, 4, bmpScreen.bmWidth * 4);
    char* outText = pImpl->tess->GetUTF8Text();
    std::string result = "";
    if (outText) {
        result = outText;
        delete[] outText;
    }

    GlobalUnlock(hDIB);
    GlobalFree(hDIB);
    DeleteObject(hBitmap);
    DeleteDC(hMemoryDC);
    ReleaseDC(NULL, hScreenDC);

    return result;
}

} // namespace ocr
} // namespace moonlight
