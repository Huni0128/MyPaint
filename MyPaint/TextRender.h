#pragma once

// 텍스트 그리기와 크기 측정. 편집 중인 텍스트와 이후의 텍스트 객체가 같은 코드를 쓴다.
// 글꼴의 lfHeight는 이미지 픽셀 단위이고, 좌표도 이미지 좌표다.
namespace TextRender
{
// 한 줄 높이 (픽셀, 최소 1)
int LineHeight(const LOGFONTW& font);

// 여러 줄 문자열이 차지하는 크기. 끝의 빈 줄도 한 줄로 센다.
CSize Measure(const LOGFONTW& font, const CString& text);

// origin을 왼쪽 위로 해서 배경 없이 그린다. 줄 바꿈은 \r\n 기준이고 자동 줄 바꿈은 하지 않는다.
void Draw(CDC& dc, const LOGFONTW& font, COLORREF color, const CString& text, CPoint origin);
}
