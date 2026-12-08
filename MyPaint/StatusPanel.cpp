#include "pch.h"
#include "StatusPanel.h"
#include "Resource.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

BEGIN_MESSAGE_MAP(CStatusPanel, CWnd)
    ON_WM_PAINT()
    ON_WM_ERASEBKGND()
    ON_WM_LBUTTONDOWN()
END_MESSAGE_MAP()

BOOL CStatusPanel::Create(CWnd* parent, UINT id)
{
    LPCTSTR className = AfxRegisterWndClass(0, ::LoadCursor(nullptr, IDC_ARROW), nullptr);
    if (!CWnd::Create(className, _T("Status"), WS_CHILD | WS_VISIBLE, CRect(0, 0, 0, 0), parent, id))
        return FALSE;
    CreateFonts();
    return TRUE;
}

void CStatusPanel::SetDpi(int dpi)
{
    m_dpi = dpi;
    CreateFonts();
    Invalidate(FALSE);
}

void CStatusPanel::CreateFonts()
{
    m_font.DeleteObject();
    m_font.CreateFont(-S(12), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, _T("맑은 고딕"));
}

void CStatusPanel::SetInfo(const Info& info)
{
    const bool changed = info.hasCursor != m_info.hasCursor || info.cursor != m_info.cursor ||
        info.hasSelection != m_info.hasSelection || info.selection != m_info.selection ||
        info.canvas != m_info.canvas || info.zoom != m_info.zoom;
    m_info = info;
    if (changed)
        Invalidate(FALSE);
}

CRect CStatusPanel::ZoomInRect() const
{
    CRect client;
    GetClientRect(&client);
    return CRect(client.right - S(36), client.top + S(3), client.right - S(8), client.bottom - S(3));
}

CRect CStatusPanel::ZoomTextRect() const
{
    const CRect plus = ZoomInRect();
    return CRect(plus.left - S(60), plus.top, plus.left, plus.bottom);
}

CRect CStatusPanel::ZoomOutRect() const
{
    const CRect text = ZoomTextRect();
    return CRect(text.left - S(28), text.top, text.left, text.bottom);
}

BOOL CStatusPanel::OnEraseBkgnd(CDC* /*pDC*/)
{
    return TRUE;
}

void CStatusPanel::OnPaint()
{
    CPaintDC paintDC(this);
    CRect client;
    GetClientRect(&client);

    CDC dc;
    dc.CreateCompatibleDC(&paintDC);
    CBitmap buffer;
    buffer.CreateCompatibleBitmap(&paintDC, client.Width(), client.Height());
    CBitmap* oldBitmap = dc.SelectObject(&buffer);

    dc.FillSolidRect(client, RGB(243, 244, 246));
    dc.FillSolidRect(0, 0, client.Width(), 1, RGB(222, 224, 228));
    dc.SetBkMode(TRANSPARENT);
    dc.SetTextColor(RGB(60, 60, 60));
    CFont* oldFont = dc.SelectObject(&m_font);

    auto drawField = [&](int left, int width, const CString& text)
    {
        CRect r(left, client.top, left + width, client.bottom);
        dc.DrawText(text, r, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        dc.FillSolidRect(left + width - S(10), client.top + S(7), 1, client.Height() - S(14), RGB(210, 212, 216));
    };

    CString text;
    if (m_info.hasCursor)
        text.Format(_T("커서  %d, %d px"), m_info.cursor.x, m_info.cursor.y);
    else
        text = _T("커서  -");
    drawField(S(12), S(170), text);

    if (m_info.hasSelection)
        text.Format(_T("선택  %d × %d px"), m_info.selection.cx, m_info.selection.cy);
    else
        text = _T("선택  -");
    drawField(S(182), S(170), text);

    text.Format(_T("도화지  %d × %d px"), m_info.canvas.cx, m_info.canvas.cy);
    drawField(S(352), S(190), text);

    // 확대 배율: [-] 100% [+]
    CRect minus = ZoomOutRect();
    CRect plus = ZoomInRect();
    CRect zoomText = ZoomTextRect();
    dc.DrawText(_T("−"), minus, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    dc.DrawText(_T("+"), plus, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    text.Format(_T("%d%%"), static_cast<int>(std::lround(m_info.zoom * 100)));
    dc.DrawText(text, zoomText, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    dc.SelectObject(oldFont);
    paintDC.BitBlt(0, 0, client.Width(), client.Height(), &dc, 0, 0, SRCCOPY);
    dc.SelectObject(oldBitmap);
}

void CStatusPanel::OnLButtonDown(UINT nFlags, CPoint point)
{
    UINT command = 0;
    if (ZoomOutRect().PtInRect(point))
        command = IDM_VIEW_ZOOM_OUT;
    else if (ZoomInRect().PtInRect(point))
        command = IDM_VIEW_ZOOM_IN;
    else if (ZoomTextRect().PtInRect(point))
        command = IDM_VIEW_ZOOM_100;

    if (command)
        GetParent()->SendMessage(WM_COMMAND, MAKEWPARAM(command, 0), 0);
    CWnd::OnLButtonDown(nFlags, point);
}
