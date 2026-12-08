#pragma once

// 아래쪽 상태 표시줄: 커서 위치, 선택 크기, 도화지 크기, 확대 배율
class CStatusPanel : public CWnd
{
public:
    struct Info
    {
        bool hasCursor = false;
        CPoint cursor;
        bool hasSelection = false;
        CSize selection;
        CSize canvas;
        double zoom = 1.0;
    };

    BOOL Create(CWnd* parent, UINT id);
    void SetDpi(int dpi);
    int GetIdealHeight() const { return S(28); }
    void SetInfo(const Info& info);

protected:
    afx_msg void OnPaint();
    afx_msg BOOL OnEraseBkgnd(CDC* pDC);
    afx_msg void OnLButtonDown(UINT nFlags, CPoint point);
    DECLARE_MESSAGE_MAP()

private:
    int S(int value) const { return MulDiv(value, m_dpi, 96); }
    void CreateFonts();
    CRect ZoomOutRect() const;
    CRect ZoomTextRect() const;
    CRect ZoomInRect() const;

    Info m_info;
    int m_dpi = 96;
    CFont m_font;
};
