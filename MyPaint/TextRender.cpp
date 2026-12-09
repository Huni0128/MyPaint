#include "pch.h"
#include "TextRender.h"

namespace TextRender
{
namespace
{
constexpr UINT kTextFormat = DT_NOPREFIX | DT_EXPANDTABS;

// 측정용 화면 호환 메모리 DC. 글꼴을 선택했다가 소멸할 때 되돌린다.
class MeasureDC
{
public:
    explicit MeasureDC(const LOGFONTW& font)
    {
        m_dc.CreateCompatibleDC(nullptr);
        m_font.CreateFontIndirect(&font);
        m_old = m_dc.SelectObject(&m_font);
    }
    ~MeasureDC() { m_dc.SelectObject(m_old); }

    CDC& dc() { return m_dc; }

private:
    CDC m_dc;
    CFont m_font;
    CFont* m_old = nullptr;
};
}

int LineHeight(const LOGFONTW& font)
{
    MeasureDC measure(font);
    TEXTMETRIC tm{};
    measure.dc().GetTextMetrics(&tm);
    return (std::max)(1L, tm.tmHeight);
}

CSize Measure(const LOGFONTW& font, const CString& text)
{
    // DT_CALCRECT는 끝의 빈 줄을 세지 않으므로 공백을 붙여서 잰다.
    MeasureDC measure(font);
    CRect rect(0, 0, 0, 0);
    measure.dc().DrawText(text + _T(" "), rect, DT_CALCRECT | kTextFormat);
    return rect.Size();
}

void Draw(CDC& dc, const LOGFONTW& font, COLORREF color, const CString& text, CPoint origin)
{
    if (text.IsEmpty())
        return;

    LOGFONTW lf = font;
    lf.lfQuality = ANTIALIASED_QUALITY;   // ClearType 색 번짐 없이 이미지에 그린다.
    CFont gdiFont;
    gdiFont.CreateFontIndirect(&lf);

    CFont* oldFont = dc.SelectObject(&gdiFont);
    const COLORREF oldColor = dc.SetTextColor(color);
    const int oldMode = dc.SetBkMode(TRANSPARENT);

    CRect rect(origin, Measure(font, text));
    dc.DrawText(text, rect, kTextFormat | DT_NOCLIP);

    dc.SetBkMode(oldMode);
    dc.SetTextColor(oldColor);
    dc.SelectObject(oldFont);
}
}
