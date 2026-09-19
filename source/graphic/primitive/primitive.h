#pragma once

#ifndef TRUE
#define TRUE 1
#endif
#ifndef FALSE
#define FALSE 0
#endif

// DxLib互換の図形描画関数
int DrawPixel(int x, int y, unsigned int Color);
int DrawLine(int x1, int y1, int x2, int y2, unsigned int Color, int Thickness = 1);
int DrawBox(int x1, int y1, int x2, int y2, unsigned int Color, int FillFlag, int LineThickness = 1);
int DrawTriangle(int x1, int y1, int x2, int y2, int x3, int y3, unsigned int Color, int FillFlag);
int DrawCircle(int x, int y, int r, unsigned int Color, int FillFlag = TRUE, int LineThickness = 1);
int DrawOval(int x, int y, int rx, int ry, unsigned int Color, int FillFlag, int LineThickness = 1);
