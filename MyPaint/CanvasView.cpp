#include "pch.h"
#include "CanvasView.h"
#include "PaintDocument.h"
#include "Shapes.h"
#include "Strokes.h"
#include "TextRender.h"
#include "Resource.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

namespace
{
const double kZoomLevels[] = { 0.125, 0.25, 0.5, 0.75, 1.0, 1.5, 2.0, 3.0, 4.0, 6.0, 8.0, 12.0, 16.0 };
constexpr double kMinZoom = 0.05;
constexpr double kMaxZoom = 16.0;
constexpr UINT_PTR kAirbrushTimer = 1;

const COLORREF kBackground = RGB(226, 231, 238);
const COLORREF kShadow = RGB(196, 203, 213);

void DrawDashedRect(CDC& dc, const CRect& rect)
{
    CPen solid(PS_SOLID, 1, RGB(255, 255, 255));
    CPen dotted(PS_DOT, 1, RGB(0, 90, 200));
    CGdiObject* oldBrush = dc.SelectStockObject(NULL_BRUSH);
    CPen* oldPen = dc.SelectObject(&solid);
    dc.Rectangle(rect);
    dc.SelectObject(&dotted);
    dc.SetBkMode(TRANSPARENT);
    dc.Rectangle(rect);
    dc.SelectObject(oldPen);
    dc.SelectObject(oldBrush);
}

CRect NormalizedRect(CPoint a, CPoint b)
{
    return CRect((std::min)(a.x, b.x), (std::min)(a.y, b.y), (std::max)(a.x, b.x), (std::max)(a.y, b.y));
}
}

BEGIN_MESSAGE_MAP(CCanvasView, CWnd)
    ON_WM_PAINT()
    ON_WM_ERASEBKGND()
    ON_WM_SIZE()
    ON_WM_HSCROLL()
    ON_WM_VSCROLL()
    ON_WM_MOUSEWHEEL()
    ON_WM_MOUSEHWHEEL()
    ON_WM_LBUTTONDOWN()
    ON_WM_LBUTTONUP()
    ON_WM_RBUTTONDOWN()
    ON_WM_RBUTTONUP()
    ON_WM_MOUSEMOVE()
    ON_WM_MOUSELEAVE()
    ON_WM_SETCURSOR()
    ON_WM_CAPTURECHANGED()
    ON_WM_TIMER()
    ON_WM_KEYDOWN()
    ON_WM_GETDLGCODE()
    ON_WM_CTLCOLOR()
    ON_EN_CHANGE(IDC_TEXT_EDIT, &CCanvasView::OnTextChanged)
END_MESSAGE_MAP()

BOOL CCanvasView::Create(CWnd* parent, UINT id, PaintDocument* doc, PaintState* state)
{
    m_doc = doc;
    m_state = state;
    LPCTSTR className = AfxRegisterWndClass(0, ::LoadCursor(nullptr, IDC_ARROW), nullptr);
    return CWnd::Create(className, _T("Canvas"),
        WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_HSCROLL | WS_VSCROLL,
        CRect(0, 0, 0, 0), parent, id);
}

void CCanvasView::SetDpi(int dpi)
{
    m_dpi = dpi;
    UpdateScrollBars();
    Invalidate(FALSE);
}

// ---------------------------------------------------------------------------
// 좌표 변환

int CCanvasView::ScaledWidth() const
{
    return (std::max)(1, static_cast<int>(std::lround(m_doc->Width() * Zoom())));
}

int CCanvasView::ScaledHeight() const
{
    return (std::max)(1, static_cast<int>(std::lround(m_doc->Height() * Zoom())));
}

CPoint CCanvasView::Origin() const
{
    // 도화지가 창보다 작으면 가운데에 놓고, 크면 스크롤 위치를 따른다.
    CRect client;
    GetClientRect(&client);
    const int w = ScaledWidth();
    const int h = ScaledHeight();
    const int m = Margin();
    const int x = (w + 2 * m <= client.Width()) ? (client.Width() - w) / 2 : m - m_scrollX;
    const int y = (h + 2 * m <= client.Height()) ? (client.Height() - h) / 2 : m - m_scrollY;
    return CPoint(x, y);
}

CPoint CCanvasView::ViewToImage(CPoint view) const
{
    const CPoint o = Origin();
    return CPoint(static_cast<int>(std::floor((view.x - o.x) / Zoom())),
        static_cast<int>(std::floor((view.y - o.y) / Zoom())));
}

CPoint CCanvasView::ImageToView(CPoint image) const
{
    const CPoint o = Origin();
    return CPoint(o.x + static_cast<int>(std::lround(image.x * Zoom())),
        o.y + static_cast<int>(std::lround(image.y * Zoom())));
}

CRect CCanvasView::ImageToView(const CRect& image) const
{
    return CRect(ImageToView(image.TopLeft()), ImageToView(image.BottomRight()));
}

CRect CCanvasView::CanvasViewRect() const
{
    const CPoint o = Origin();
    return CRect(o.x, o.y, o.x + ScaledWidth(), o.y + ScaledHeight());
}

bool CCanvasView::InsideImage(CPoint image) const
{
    return image.x >= 0 && image.y >= 0 && image.x < m_doc->Width() && image.y < m_doc->Height();
}

// ---------------------------------------------------------------------------
// 스크롤, 확대/축소

void CCanvasView::UpdateScrollBars()
{
    if (m_updatingScroll || !GetSafeHwnd())
        return;
    m_updatingScroll = true;

    // 스크롤 막대가 나타나거나 사라지면 클라이언트 크기가 바뀌므로 두 번 계산한다.
    for (int pass = 0; pass < 2; ++pass)
    {
        CRect client;
        GetClientRect(&client);
        const int contentW = ScaledWidth() + 2 * Margin();
        const int contentH = ScaledHeight() + 2 * Margin();
        m_scrollX = std::clamp(m_scrollX, 0, (std::max)(0, contentW - client.Width()));
        m_scrollY = std::clamp(m_scrollY, 0, (std::max)(0, contentH - client.Height()));

        SCROLLINFO si{ sizeof(si) };
        si.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
        si.nMin = 0;
        si.nMax = contentW - 1;
        si.nPage = static_cast<UINT>((std::max)(0, client.Width()));
        si.nPos = m_scrollX;
        SetScrollInfo(SB_HORZ, &si, TRUE);

        si.nMax = contentH - 1;
        si.nPage = static_cast<UINT>((std::max)(0, client.Height()));
        si.nPos = m_scrollY;
        SetScrollInfo(SB_VERT, &si, TRUE);
    }
    m_updatingScroll = false;
}

void CCanvasView::ScrollTo(int x, int y)
{
    m_scrollX = x;
    m_scrollY = y;
    UpdateScrollBars();
    PositionTextEdit();
    Invalidate(FALSE);
}

void CCanvasView::ZoomAt(double zoom, CPoint anchor)
{
    zoom = std::clamp(zoom, kMinZoom, kMaxZoom);
    const double old = Zoom();
    if (std::abs(zoom - old) < 1e-9)
        return;

    CommitText();

    // anchor 아래의 이미지 점이 확대 후에도 같은 화면 위치에 오도록 스크롤을 맞춘다.
    const CPoint o = Origin();
    const double ix = (anchor.x - o.x) / old;
    const double iy = (anchor.y - o.y) / old;
    m_state->zoom = zoom;
    m_scrollX = static_cast<int>(std::lround(Margin() + ix * zoom - anchor.x));
    m_scrollY = static_cast<int>(std::lround(Margin() + iy * zoom - anchor.y));

    UpdateScrollBars();
    Invalidate(FALSE);
    Notify(kRefreshStatus);
}

void CCanvasView::ZoomStep(bool zoomIn, CPoint anchor)
{
    const double z = Zoom();
    double next = z;
    if (zoomIn)
    {
        for (double level : kZoomLevels)
        {
            if (level > z * 1.0001)
            {
                next = level;
                break;
            }
        }
    }
    else
    {
        for (double level : kZoomLevels)
        {
            if (level < z * 0.9999)
                next = level;
        }
    }
    ZoomAt(next, anchor);
}

void CCanvasView::ZoomIn()
{
    CRect client;
    GetClientRect(&client);
    ZoomStep(true, client.CenterPoint());
}

void CCanvasView::ZoomOut()
{
    CRect client;
    GetClientRect(&client);
    ZoomStep(false, client.CenterPoint());
}

void CCanvasView::ZoomTo(double zoom)
{
    CRect client;
    GetClientRect(&client);
    ZoomAt(zoom, client.CenterPoint());
}

void CCanvasView::ZoomToFit()
{
    // 스크롤 막대가 사라진 뒤의 크기를 기준으로 계산한다.
    CRect window;
    GetWindowRect(&window);
    const double zx = static_cast<double>(window.Width() - 2 * Margin()) / m_doc->Width();
    const double zy = static_cast<double>(window.Height() - 2 * Margin()) / m_doc->Height();
    CommitText();
    m_state->zoom = std::clamp((std::min)(zx, zy), kMinZoom, kMaxZoom);
    m_scrollX = m_scrollY = 0;
    UpdateScrollBars();
    Invalidate(FALSE);
    Notify(kRefreshStatus);
}

void CCanvasView::OnHScroll(UINT nSBCode, UINT /*nPos*/, CScrollBar* /*pScrollBar*/)
{
    SCROLLINFO si{ sizeof(si), SIF_ALL };
    GetScrollInfo(SB_HORZ, &si);
    int pos = m_scrollX;
    switch (nSBCode)
    {
    case SB_LINELEFT:      pos -= S(20); break;
    case SB_LINERIGHT:     pos += S(20); break;
    case SB_PAGELEFT:      pos -= static_cast<int>(si.nPage); break;
    case SB_PAGERIGHT:     pos += static_cast<int>(si.nPage); break;
    case SB_THUMBTRACK:
    case SB_THUMBPOSITION: pos = si.nTrackPos; break;
    case SB_LEFT:          pos = 0; break;
    case SB_RIGHT:         pos = si.nMax; break;
    default: return;
    }
    ScrollTo(pos, m_scrollY);
}

void CCanvasView::OnVScroll(UINT nSBCode, UINT /*nPos*/, CScrollBar* /*pScrollBar*/)
{
    SCROLLINFO si{ sizeof(si), SIF_ALL };
    GetScrollInfo(SB_VERT, &si);
    int pos = m_scrollY;
    switch (nSBCode)
    {
    case SB_LINEUP:        pos -= S(20); break;
    case SB_LINEDOWN:      pos += S(20); break;
    case SB_PAGEUP:        pos -= static_cast<int>(si.nPage); break;
    case SB_PAGEDOWN:      pos += static_cast<int>(si.nPage); break;
    case SB_THUMBTRACK:
    case SB_THUMBPOSITION: pos = si.nTrackPos; break;
    case SB_TOP:           pos = 0; break;
    case SB_BOTTOM:        pos = si.nMax; break;
    default: return;
    }
    ScrollTo(m_scrollX, pos);
}

BOOL CCanvasView::OnMouseWheel(UINT nFlags, short zDelta, CPoint pt)
{
    if (nFlags & MK_CONTROL)
    {
        ScreenToClient(&pt);
        ZoomStep(zDelta > 0, pt);
    }
    else if (nFlags & MK_SHIFT)
    {
        ScrollTo(m_scrollX - zDelta * S(60) / WHEEL_DELTA, m_scrollY);
    }
    else
    {
        ScrollTo(m_scrollX, m_scrollY - zDelta * S(60) / WHEEL_DELTA);
    }
    return TRUE;
}

void CCanvasView::OnMouseHWheel(UINT /*nFlags*/, short zDelta, CPoint /*pt*/)
{
    ScrollTo(m_scrollX + zDelta * S(60) / WHEEL_DELTA, m_scrollY);
}

void CCanvasView::OnSize(UINT nType, int cx, int cy)
{
    CWnd::OnSize(nType, cx, cy);
    UpdateScrollBars();
    PositionTextEdit();
    Invalidate(FALSE);
}

// ---------------------------------------------------------------------------
// 그리기

BOOL CCanvasView::OnEraseBkgnd(CDC* /*pDC*/)
{
    return TRUE;   // OnPaint에서 이중 버퍼로 전부 그린다.
}

void CCanvasView::OnPaint()
{
    CPaintDC paintDC(this);
    CRect client;
    GetClientRect(&client);
    if (client.IsRectEmpty())
        return;

    CDC dc;
    dc.CreateCompatibleDC(&paintDC);
    CBitmap buffer;
    buffer.CreateCompatibleBitmap(&paintDC, client.Width(), client.Height());
    CBitmap* oldBitmap = dc.SelectObject(&buffer);

    dc.FillSolidRect(client, kBackground);

    const CRect canvasRect = CanvasViewRect();
    CRect shadow = canvasRect;
    shadow.OffsetRect(S(3), S(3));
    dc.FillSolidRect(shadow, kShadow);

    // 화면에 보이는 부분만 합성 이미지(비트맵 + 객체)에서 잘라 확대해 그린다.
    const double z = Zoom();
    const CPoint o = Origin();
    const int ix0 = (std::max)(0, static_cast<int>(std::floor((client.left - o.x) / z)));
    const int iy0 = (std::max)(0, static_cast<int>(std::floor((client.top - o.y) / z)));
    const int ix1 = (std::min)(m_doc->Width(), static_cast<int>(std::ceil((client.right - o.x) / z)));
    const int iy1 = (std::min)(m_doc->Height(), static_cast<int>(std::ceil((client.bottom - o.y) / z)));
    if (ix1 > ix0 && iy1 > iy0)
    {
        const CRect dest(ImageToView(CPoint(ix0, iy0)), ImageToView(CPoint(ix1, iy1)));
        if (z < 1.0)
        {
            dc.SetStretchBltMode(HALFTONE);
            SetBrushOrgEx(dc, 0, 0, nullptr);
        }
        else
        {
            dc.SetStretchBltMode(COLORONCOLOR);
        }
        // 드래그 중인 도형이 있으면 보이는 부분만 복사해 그 위에 그린다.
        // 문서의 합성 이미지는 그대로 두므로 드래그 중에는 큰 이미지 전체를 다시 만들지 않는다.
        const CRect visible(ix0, iy0, ix1, iy1);
        CImage* source = &m_doc->Composite();
        CRect sourceRect = visible;
        ImageOps::ImagePtr withPreview;
        if (m_preview)
            withPreview = ImageOps::CopyRect(*source, visible, ImageOps::kWhite);
        if (withPreview)
        {
            CImageDC hdc(*withPreview);
            CDC* previewDC = CDC::FromHandle(hdc);
            const int saved = previewDC->SaveDC();   // CImage는 DC를 캐시해 다른 이미지와 함께 쓰므로 바꾼 좌표 원점을 되돌려 둔다.
            previewDC->SetViewportOrg(-ix0, -iy0);   // 이미지 좌표로 그리도록
            PaintObjects::Render(*previewDC, *m_preview);
            previewDC->RestoreDC(saved);
            source = withPreview.get();
            sourceRect = CRect(CPoint(0, 0), visible.Size());
        }
        source->StretchBlt(dc, dest, sourceRect, SRCCOPY);

        // 눈금선 (400% 이상에서만)
        if (m_state->showGrid && z >= 4.0)
        {
            CPen gridPen(PS_SOLID, 1, RGB(205, 205, 205));
            CPen* oldPen = dc.SelectObject(&gridPen);
            for (int x = ix0; x <= ix1; ++x)
            {
                const int vx = ImageToView(CPoint(x, 0)).x;
                dc.MoveTo(vx, dest.top);
                dc.LineTo(vx, dest.bottom);
            }
            for (int y = iy0; y <= iy1; ++y)
            {
                const int vy = ImageToView(CPoint(0, y)).y;
                dc.MoveTo(dest.left, vy);
                dc.LineTo(dest.right, vy);
            }
            dc.SelectObject(oldPen);
        }
    }

    DrawOverlays(dc);

    paintDC.BitBlt(0, 0, client.Width(), client.Height(), &dc, 0, 0, SRCCOPY);
    dc.SelectObject(oldBitmap);
}

void CCanvasView::DrawOverlays(CDC& dc)
{
    const CRect canvasRect = CanvasViewRect();

    // 떠 있는 선택 영역 (도화지 밖은 잘라서 보여 준다)
    if (m_float)
    {
        const CRect dest = ImageToView(m_selRect);
        dc.SaveDC();
        dc.IntersectClipRect(canvasRect);
        dc.SetStretchBltMode(Zoom() < 1.0 ? HALFTONE : COLORONCOLOR);
        SetBrushOrgEx(dc, 0, 0, nullptr);
        m_float->StretchBlt(dc, dest, CRect(0, 0, m_float->GetWidth(), m_float->GetHeight()), SRCCOPY);
        dc.RestoreDC(-1);
    }

    if (m_hasSelection || m_action == Action::Selecting)
    {
        CRect r = ImageToView(m_selRect);
        r.InflateRect(1, 1);
        DrawDashedRect(dc, r);
    }

    // 선택한 객체: 도형은 상자, 텍스트는 경계에 점선을 두르고(선은 생략) 크기 조절 핸들을 그린다.
    if (const PaintObject* object = SelectedObject())
    {
        const ShapeObject* shape = std::get_if<ShapeObject>(&object->data);
        if (!shape)
        {
            CRect r = ImageToView(PaintObjects::Bounds(*object));
            r.InflateRect(S(3), S(3));
            DrawDashedRect(dc, r);
        }
        else if (shape->kind != ShapeKind::Line)
        {
            DrawDashedRect(dc, ShapeFrameView(*shape));
        }

        CPen pen(PS_SOLID, 1, RGB(0, 90, 200));
        CBrush brush(RGB(255, 255, 255));
        CPen* oldPen = dc.SelectObject(&pen);
        CBrush* oldBrush = dc.SelectObject(&brush);
        for (const auto& handle : ObjectHandleCenters())
            dc.Rectangle(ObjectHandleRect(handle.second));
        dc.SelectObject(oldBrush);
        dc.SelectObject(oldPen);
    }

    if (IsTextEditing())
    {
        CRect r = ImageToView(m_textRect);
        r.InflateRect(2, 2);
        DrawDashedRect(dc, r);
    }

    // 캔버스 크기 조절 핸들
    if (m_action == Action::ResizeCanvas)
    {
        const CPoint o = Origin();
        CRect preview(o, CSize(static_cast<int>(std::lround(m_resizeSize.cx * Zoom())),
            static_cast<int>(std::lround(m_resizeSize.cy * Zoom()))));
        DrawDashedRect(dc, preview);
    }
    else
    {
        CPen pen(PS_SOLID, 1, RGB(90, 90, 90));
        CBrush brush(RGB(255, 255, 255));
        CPen* oldPen = dc.SelectObject(&pen);
        CBrush* oldBrush = dc.SelectObject(&brush);
        for (Handle h : { Handle::Right, Handle::Bottom, Handle::Corner })
            dc.Rectangle(HandleRect(h));
        dc.SelectObject(oldBrush);
        dc.SelectObject(oldPen);
    }

    // 지우개 크기 표시
    const CRect eraser = EraserViewRect();
    if (!eraser.IsRectEmpty())
    {
        CPen pen(PS_SOLID, 1, RGB(0, 0, 0));
        CPen* oldPen = dc.SelectObject(&pen);
        CGdiObject* oldBrush = dc.SelectStockObject(NULL_BRUSH);
        dc.Rectangle(eraser);
        dc.SelectObject(oldBrush);
        dc.SelectObject(oldPen);
    }
}

CRect CCanvasView::HandleRect(Handle handle) const
{
    const CRect c = CanvasViewRect();
    const int half = S(3);
    CPoint center;
    switch (handle)
    {
    case Handle::Right:  center = CPoint(c.right + half + 1, (c.top + c.bottom) / 2); break;
    case Handle::Bottom: center = CPoint((c.left + c.right) / 2, c.bottom + half + 1); break;
    case Handle::Corner: center = CPoint(c.right + half + 1, c.bottom + half + 1); break;
    default: return CRect();
    }
    return CRect(center.x - half, center.y - half, center.x + half + 1, center.y + half + 1);
}

CCanvasView::Handle CCanvasView::HitHandle(CPoint view) const
{
    for (Handle h : { Handle::Corner, Handle::Right, Handle::Bottom })
    {
        CRect r = HandleRect(h);
        r.InflateRect(S(3), S(3));
        if (r.PtInRect(view))
            return h;
    }
    return Handle::None;
}

CRect CCanvasView::EraserViewRect() const
{
    if (!m_mouseInside || m_state->tool != Tool::Eraser || m_action == Action::ResizeCanvas)
        return CRect();
    const int size = m_state->EraserSize();
    const CPoint tl(m_hoverImage.x - size / 2, m_hoverImage.y - size / 2);
    return ImageToView(CRect(tl, CSize(size, size)));
}

void CCanvasView::InvalidateImageRect(const CRect& imageRect)
{
    CRect r = ImageToView(imageRect);
    r.InflateRect(2, 2);
    InvalidateRect(r, FALSE);
}

void CCanvasView::Notify(WPARAM flags)
{
    if (CWnd* parent = GetParent())
        parent->SendMessage(WM_APP_REFRESH, flags);
}

// ---------------------------------------------------------------------------
// 마우스

void CCanvasView::OnLButtonDown(UINT /*nFlags*/, CPoint point)
{
    BeginAction(point, 1);
}

void CCanvasView::OnRButtonDown(UINT /*nFlags*/, CPoint point)
{
    BeginAction(point, 2);
}

void CCanvasView::OnLButtonUp(UINT /*nFlags*/, CPoint /*point*/)
{
    if (m_action != Action::None && m_button == 1)
        FinishAction();
}

void CCanvasView::OnRButtonUp(UINT /*nFlags*/, CPoint point)
{
    if (m_action != Action::None)
    {
        if (m_button == 2)
            FinishAction();
        return;
    }
    if (m_state->tool != Tool::Select)
        return;

    // 픽셀 선택 영역 밖에서 객체를 누르면 그 객체를 선택하고 객체 메뉴를 함께 보여 준다.
    const CPoint image = ViewToImage(point);
    if (!(m_hasSelection && m_selRect.PtInRect(image)))
    {
        if (const ObjectId hit = ObjectAt(image); hit != kNoObject)
        {
            ClearSelection(true);
            SetSelectedObject(hit);
        }
    }
    ShowContextMenu(point);
}

void CCanvasView::BeginAction(CPoint point, int button)
{
    SetFocus();

    if (m_action != Action::None)
    {
        // 그리는 도중 다른 버튼을 누르면 취소 (그림판과 같은 동작)
        if (button != m_button)
            CancelAction();
        return;
    }

    // 선택한 객체의 크기 조절 핸들이 다른 객체와 도화지 크기 핸들보다 우선한다.
    if (button == 1)
    {
        const ResizeHandle objectHandle = ObjectHandleAt(point);
        if (objectHandle != ResizeHandle::None)
        {
            BeginResizeObject(objectHandle, point);
            return;
        }
    }

    if (button == 1)
    {
        const Handle handle = HitHandle(point);
        if (handle != Handle::None)
        {
            CommitPending();
            m_handle = handle;
            m_resizeSize = CSize(m_doc->Width(), m_doc->Height());
            StartCapture(Action::ResizeCanvas, button);
            Invalidate(FALSE);
            return;
        }
    }

    const CPoint image = ViewToImage(point);

    // 텍스트 편집 중 바깥을 누르면 확정만 한다.
    if (IsTextEditing())
    {
        CommitText();
        if (m_state->tool == Tool::Text)
            return;
    }

    switch (m_state->tool)
    {
    case Tool::Select:
        if (button == 1)
            BeginSelect(image);
        break;
    case Tool::Pencil:
    case Tool::Brush:
    case Tool::Eraser:
        BeginFreehand(image, button);
        break;
    case Tool::Shape:
        BeginShape(image, button);
        break;
    case Tool::Fill:
        FillAt(image, button);
        break;
    case Tool::Picker:
        PickColor(image, button);
        break;
    case Tool::Text:
        if (button != 1)
            break;
        // 맨 위 객체가 텍스트면 그 텍스트를 다시 편집하고, 아니면 새 텍스트를 시작한다.
        if (const ObjectId hit = ObjectAt(image); IsTextObject(hit))
            EditTextObject(hit);
        else if (InsideImage(image))
            BeginText(image);
        break;
    case Tool::Magnifier:
        ZoomStep(button == 1, point);
        break;
    }
}

void CCanvasView::StartCapture(Action action, int button)
{
    m_action = action;
    m_button = button;
    SetCapture();
}

void CCanvasView::OnMouseMove(UINT /*nFlags*/, CPoint point)
{
    if (!m_trackingLeave)
    {
        TRACKMOUSEEVENT tme{ sizeof(tme), TME_LEAVE, m_hWnd, 0 };
        m_trackingLeave = TrackMouseEvent(&tme) != FALSE;
    }

    const CRect oldEraser = EraserViewRect();
    const CPoint image = ViewToImage(point);
    m_mouseInside = true;
    m_hoverImage = image;

    if (m_state->tool == Tool::Eraser)
    {
        CRect r = oldEraser;
        r.InflateRect(2, 2);
        InvalidateRect(r, FALSE);
        r = EraserViewRect();
        r.InflateRect(2, 2);
        InvalidateRect(r, FALSE);
    }

    switch (m_action)
    {
    case Action::Freehand:
        StrokeSegment(m_last, image);
        m_last = image;
        break;

    case Action::Shape:
        UpdateShape(image);
        break;

    case Action::Selecting:
    {
        const CPoint c(std::clamp(static_cast<int>(image.x), 0, m_doc->Width()),
            std::clamp(static_cast<int>(image.y), 0, m_doc->Height()));
        m_selRect = NormalizedRect(m_selStart, c);
        Invalidate(FALSE);
        break;
    }

    case Action::MovingSelection:
    {
        const CSize size = m_selRect.Size();
        m_selRect = CRect(CPoint(image.x - m_dragOffset.x, image.y - m_dragOffset.y), size);
        Invalidate(FALSE);
        break;
    }

    case Action::MovingObject:
        UpdateMoveObject(image);
        break;

    case Action::ResizingObject:
        UpdateResizeObject(image);
        break;

    case Action::ResizeCanvas:
    {
        CSize size(m_doc->Width(), m_doc->Height());
        if (m_handle == Handle::Right || m_handle == Handle::Corner)
            size.cx = std::clamp(static_cast<int>(image.x), 1, ImageOps::kMaxImageSide);
        if (m_handle == Handle::Bottom || m_handle == Handle::Corner)
            size.cy = std::clamp(static_cast<int>(image.y), 1, ImageOps::kMaxImageSide);
        m_resizeSize = size;
        Invalidate(FALSE);
        break;
    }

    default:
        break;
    }

    Notify(kRefreshStatus);
}

void CCanvasView::OnMouseLeave()
{
    m_trackingLeave = false;
    const CRect eraser = EraserViewRect();
    m_mouseInside = false;
    if (!eraser.IsRectEmpty())
    {
        CRect r = eraser;
        r.InflateRect(2, 2);
        InvalidateRect(r, FALSE);
    }
    Notify(kRefreshStatus);
}

BOOL CCanvasView::OnSetCursor(CWnd* pWnd, UINT nHitTest, UINT message)
{
    if (nHitTest != HTCLIENT)
        return CWnd::OnSetCursor(pWnd, nHitTest, message);

    CPoint point;
    GetCursorPos(&point);
    ScreenToClient(&point);

    LPCTSTR cursor = IDC_CROSS;
    switch (HitHandle(point))
    {
    case Handle::Right:  cursor = IDC_SIZEWE; break;
    case Handle::Bottom: cursor = IDC_SIZENS; break;
    case Handle::Corner: cursor = IDC_SIZENWSE; break;
    default:
    {
        const CPoint image = ViewToImage(point);
        switch (m_state->tool)
        {
        case Tool::Select:
            // 옮길 수 있는 것(선택 영역 안쪽, 객체) 위에서는 이동 커서
            cursor = ((m_hasSelection && m_selRect.PtInRect(image)) || ObjectAt(image) != kNoObject)
                ? IDC_SIZEALL : IDC_CROSS;
            break;
        case Tool::Text:
            cursor = IDC_IBEAM;
            break;
        case Tool::Eraser:
            // 도화지 위에서는 지우개 사각형만 보여 준다.
            cursor = InsideImage(image) ? nullptr : IDC_ARROW;
            break;
        default:
            break;
        }
        break;
    }
    }

    // 선택한 객체의 크기 조절 핸들이 다른 객체와 도화지 크기 핸들보다 우선한다.
    const ResizeHandle objectHandle = ObjectHandleAt(point);
    if (objectHandle != ResizeHandle::None)
        cursor = ObjectHandleCursor(objectHandle);

    ::SetCursor(cursor ? ::LoadCursor(nullptr, cursor) : nullptr);
    return TRUE;
}

void CCanvasView::OnCaptureChanged(CWnd* pWnd)
{
    // Alt+Tab 등으로 마우스 캡처를 잃으면 진행 중인 작업을 그대로 마무리한다.
    if (m_action != Action::None)
        FinishAction();
    CWnd::OnCaptureChanged(pWnd);
}

void CCanvasView::FinishAction()
{
    const Action action = m_action;
    ObjectId editText = kNoObject;
    m_action = Action::None;   // ReleaseCapture → OnCaptureChanged 재진입 방지
    KillTimer(kAirbrushTimer);
    if (GetCapture() == this)
        ReleaseCapture();

    switch (action)
    {
    case Action::Freehand:
        SplitErasedObjects();   // 지우개로 그림 조각이 된 객체를 조각별로 나눈다(없으면 아무것도 안 함).
        // 자국 객체는 아래 도형과 같이 추가한다. 에어브러시, 지우개는 m_preview가 없다.
        [[fallthrough]];
    case Action::Shape:
        // 도형은 드래그 없이 클릭만 했으면 미리보기가 없으므로 기록도 남지 않는다.
        // 도화지 밖에만 그려진 객체는 보이지 않고 선택할 수도 없으므로 버린다.
        if (m_preview && CRect().IntersectRect(PaintObjects::Bounds(*m_preview),
                CRect(0, 0, m_doc->Width(), m_doc->Height())))
        {
            m_doc->PushUndo();
            m_doc->AddObject(std::move(m_preview->data));
        }
        m_preview.reset();
        break;

    case Action::Selecting:
        m_hasSelection = m_selRect.Width() > 0 && m_selRect.Height() > 0;
        break;

    case Action::MovingObject:
        // 끌었다가 제자리로 돌아왔으면 바뀐 것이 없으므로 기록을 버린다.
        if (m_objectMovePushed && m_objectMoved == CSize(0, 0))
            m_doc->DiscardLastUndo();
        // 텍스트를 끌지 않고 클릭만 했으면 다시 편집한다. (끌면 지금처럼 이동)
        if (!m_objectMovePushed && IsTextObject(m_selectedObject))
            editText = m_selectedObject;
        break;

    case Action::ResizingObject:
    {
        // 끌었다가 처음 크기로 돌아왔으면 기록을 버린다.
        const PaintObject* object = SelectedObject();
        const ShapeObject* now = object ? std::get_if<ShapeObject>(&object->data) : nullptr;
        const ShapeObject* before = m_resizeOriginal ? std::get_if<ShapeObject>(&m_resizeOriginal->data) : nullptr;
        if (m_objectMovePushed && now && before && now->p0 == before->p0 && now->p1 == before->p1)
            m_doc->DiscardLastUndo();
        m_resizeOriginal.reset();
        m_objectHandle = ResizeHandle::None;
        break;
    }

    case Action::ResizeCanvas:
        if (m_resizeSize != CSize(m_doc->Width(), m_doc->Height()))
        {
            ImageOps::ImagePtr resized = ImageOps::ResizeCanvas(m_doc->Image(),
                m_resizeSize.cx, m_resizeSize.cy, ImageOps::kWhite);
            if (resized)
            {
                m_doc->PushUndo();
                m_doc->ReplaceImage(std::move(resized));
                UpdateScrollBars();
            }
        }
        break;

    default:
        break;
    }

    Invalidate(FALSE);
    Notify(kRefreshAll);

    if (editText != kNoObject)
        EditTextObject(editText);
}

void CCanvasView::CancelAction()
{
    const Action action = m_action;
    m_action = Action::None;
    KillTimer(kAirbrushTimer);
    if (GetCapture() == this)
        ReleaseCapture();

    switch (action)
    {
    case Action::Freehand:
        if (m_preview)
            m_preview.reset();          // 자국 객체: 아직 문서에 아무것도 남기지 않았다.
        else
            m_doc->DiscardLastUndo();   // 에어브러시, 지우개 (그림 조각으로 바꾼 객체도 되돌아간다)
        m_erasedObjects.clear();
        break;
    case Action::Shape:
        m_preview.reset();   // 아직 문서에 아무것도 남기지 않았다.
        break;
    case Action::Selecting:
        m_hasSelection = false;
        break;
    case Action::MovingSelection:
        m_selRect = CRect(m_moveOrigin, m_selRect.Size());
        break;
    case Action::MovingObject:
        if (m_objectMovePushed)
            m_doc->DiscardLastUndo();   // 끌기 전 위치와 기록으로 되돌린다.
        break;
    case Action::ResizingObject:
        if (m_objectMovePushed)
            m_doc->DiscardLastUndo();   // 처음 크기와 기록으로 되돌린다.
        m_resizeOriginal.reset();
        m_objectHandle = ResizeHandle::None;
        break;
    default:
        break;
    }

    Invalidate(FALSE);
    Notify(kRefreshAll);
}

void CCanvasView::OnTimer(UINT_PTR nIDEvent)
{
    if (nIDEvent == kAirbrushTimer && m_action == Action::Freehand)
    {
        Spray(m_last);   // 마우스를 멈추고 있어도 계속 뿌린다.
        return;
    }
    CWnd::OnTimer(nIDEvent);
}

// ---------------------------------------------------------------------------
// 자유 그리기 (연필, 브러시, 지우개)

void CCanvasView::BeginFreehand(CPoint image, int button)
{
    if (m_state->tool == Tool::Eraser)
        m_strokeColor = m_state->color2;
    else
        m_strokeColor = (button == 1) ? m_state->color1 : m_state->color2;

    m_last = image;
    StartCapture(Action::Freehand, button);

    // 연필, 브러시, 캘리그래피는 자국 객체로 남긴다. 그리는 동안에는 m_preview에만 점을 모으고
    // 문서(비트맵, 객체 목록, 기록)는 손을 뗄 때 한 번에 바꾼다.
    if (const std::optional<StrokeKind> kind = StrokeKindForTool())
    {
        StrokeObject stroke;
        stroke.kind = *kind;
        stroke.points.push_back(image);
        stroke.width = m_state->StrokeWidth();
        stroke.color = m_strokeColor;
        m_preview = PaintObject{ kNoObject, std::move(stroke) };
        InvalidateStroke(image, image);
        return;
    }

    // 에어브러시와 지우개는 비트맵에 바로 그린다.
    m_doc->PushUndo();
    StrokeSegment(image, image);
    if (m_state->tool == Tool::Brush && m_state->brush == BrushKind::Airbrush)
        SetTimer(kAirbrushTimer, 30, nullptr);

    Notify(kRefreshAll);
}

std::optional<StrokeKind> CCanvasView::StrokeKindForTool() const
{
    switch (m_state->tool)
    {
    case Tool::Pencil:
        return StrokeKind::Pencil;
    case Tool::Brush:
        if (m_state->brush == BrushKind::Round)
            return StrokeKind::Brush;
        if (m_state->brush == BrushKind::Calligraphy)
            return StrokeKind::Calligraphy;
        return std::nullopt;   // 에어브러시는 객체로 만들지 않는다.
    default:
        return std::nullopt;
    }
}

void CCanvasView::StrokeSegment(CPoint a, CPoint b)
{
    // 자국 객체를 그리는 중이면 점만 더한다.
    if (StrokeObject* stroke = m_preview ? std::get_if<StrokeObject>(&m_preview->data) : nullptr)
    {
        if (stroke->points.back() != b)
        {
            stroke->points.push_back(b);
            InvalidateStroke(a, b);
        }
        return;
    }

    if (m_state->tool == Tool::Brush && m_state->brush == BrushKind::Airbrush)
    {
        Spray(b);
        return;
    }
    if (m_state->tool != Tool::Eraser)
        return;

    // 지우개: 지나가는 자리의 객체는 그림 조각으로 바꿔 지우고, 비트맵도 지운다. (기록은 BeginFreehand에서 남겼다)
    const int size = m_state->EraserSize();
    EraseObjectsAlong(a, b, size);
    {
        CImageDC hdc(m_doc->Image());
        Strokes::DrawSquareLine(*CDC::FromHandle(hdc), a, b, size, m_strokeColor);
    }

    CRect dirty = NormalizedRect(a, b);
    dirty.InflateRect(size + 2, size + 2);
    InvalidateImageRect(dirty);
}

void CCanvasView::InvalidateStroke(CPoint a, CPoint b)
{
    const int width = m_state->StrokeWidth();
    const int reach = (std::max)(width, Strokes::CalligraphyNib(width)) + 2;
    CRect dirty = NormalizedRect(a, b);
    dirty.InflateRect(reach, reach);
    InvalidateImageRect(dirty);
}

void CCanvasView::EraseObjectsAlong(CPoint a, CPoint b, int size)
{
    CRect area = NormalizedRect(a, b);
    area.InflateRect(size, size);
    const std::vector<ObjectId> candidates = m_doc->ObjectsIntersecting(area);
    if (candidates.empty())
        return;

    // 지우개(한 변이 size인 정사각형)가 지나가는 점들에서 실제로 객체에 닿는지 먼저 본다.
    // 닿지 않은 도형, 텍스트는 그림으로 바꾸지 않고 그대로 둔다.
    const int tolerance = size / 2 + 1;
    const double length = std::hypot(b.x - a.x, b.y - a.y);
    const int steps = (std::max)(1, static_cast<int>(std::ceil(length / (std::max)(1, size / 2))));
    for (const ObjectId id : candidates)
    {
        const PaintObject* object = std::as_const(*m_doc).FindObject(id);
        bool touched = false;
        for (int i = 0; object && !touched && i <= steps; ++i)
        {
            const CPoint p(a.x + MulDiv(b.x - a.x, i, steps), a.y + MulDiv(b.y - a.y, i, steps));
            touched = PaintObjects::HitTest(*object, p, tolerance);
        }
        if (!touched)
            continue;

        // 그림 조각으로 바꿔서 지운다. 실제로 지운 픽셀이 있을 때만 객체를 바꾼다.
        std::optional<ImageObject> piece = PaintObjects::ToImage(*object);
        if (!piece || !PaintObjects::EraseAlong(*piece, a, b, size))
            continue;
        m_doc->FindObject(id)->data = std::move(*piece);
        if (std::find(m_erasedObjects.begin(), m_erasedObjects.end(), id) == m_erasedObjects.end())
            m_erasedObjects.push_back(id);
    }
}

void CCanvasView::SplitErasedObjects()
{
    // 지우는 동안에는 객체 하나에 구멍만 내고, 손을 뗄 때 떨어진 조각마다 객체를 나눈다.
    // 첫 조각이 원래 번호와 그리기 순서를 이어받고, 나머지는 바로 위에 차례로 놓인다.
    for (const ObjectId id : m_erasedObjects)
    {
        PaintObject* object = m_doc->FindObject(id);
        const ImageObject* piece = object ? std::get_if<ImageObject>(&object->data) : nullptr;
        if (!piece)
            continue;

        std::vector<ImageObject> pieces = PaintObjects::SplitPieces(*piece);
        if (pieces.empty())
        {
            m_doc->RemoveObject(id);   // 전부 지웠다.
            if (m_selectedObject == id)
                SetSelectedObject(kNoObject);
            continue;
        }
        object->data = std::move(pieces.front());
        std::vector<ObjectData> rest;
        for (size_t i = 1; i < pieces.size(); ++i)
            rest.emplace_back(std::move(pieces[i]));
        if (!rest.empty())
            m_doc->InsertObjectsAfter(id, std::move(rest));
    }
    m_erasedObjects.clear();
}

void CCanvasView::Spray(CPoint center)
{
    CImage& image = m_doc->Image();
    const int radius = (std::max)(4, m_state->StrokeWidth() * 3);
    const int count = std::clamp(radius * radius / 6, 6, 400);
    const uint32_t pixel = ImageOps::ToPixel(m_strokeColor);

    std::uniform_real_distribution<double> angle(0.0, 6.283185307179586);
    std::uniform_real_distribution<double> unit(0.0, 1.0);

    GdiFlush();
    for (int i = 0; i < count; ++i)
    {
        const double t = angle(m_rng);
        const double r = radius * std::sqrt(unit(m_rng));   // 원 안에 고르게 분포
        const int x = center.x + static_cast<int>(std::lround(r * std::cos(t)));
        const int y = center.y + static_cast<int>(std::lround(r * std::sin(t)));
        if (InsideImage(CPoint(x, y)))
            ImageOps::Row(image, y)[x] = pixel;
    }

    CRect dirty(center, center);
    dirty.InflateRect(radius + 2, radius + 2);
    InvalidateImageRect(dirty);
}

// ---------------------------------------------------------------------------
// 도형

// 드래그 중에는 문서(비트맵, 객체 목록, 기록)를 건드리지 않고 m_preview만 바꾼다.
// 마우스를 떼면(FinishAction) 그때 기록을 남기고 객체를 추가한다.

void CCanvasView::BeginShape(CPoint image, int button)
{
    m_shapeStart = m_shapeEnd = image;
    m_preview.reset();
    StartCapture(Action::Shape, button);
}

void CCanvasView::UpdateShape(CPoint image)
{
    CPoint end = image;
    if (GetKeyState(VK_SHIFT) < 0)
        end = Shapes::Constrain(m_state->shape, m_shapeStart, image);
    if (end == m_shapeEnd)
        return;

    InvalidatePreview();   // 이전 모양 영역
    m_shapeEnd = end;
    if (m_shapeStart != m_shapeEnd)
        m_preview = PaintObject{ kNoObject, MakeShape(m_shapeStart, m_shapeEnd) };
    else
        m_preview.reset();
    InvalidatePreview();   // 새 모양 영역
}

ShapeObject CCanvasView::MakeShape(CPoint p0, CPoint p1) const
{
    ShapeObject shape;
    shape.kind = m_state->shape;
    shape.p0 = p0;
    shape.p1 = p1;

    ShapeStyle& style = shape.style;
    // 왼쪽 버튼: 윤곽선 = 색 1, 채우기 = 색 2 / 오른쪽 버튼은 반대
    style.outlineColor = (m_button == 1) ? m_state->color1 : m_state->color2;
    style.fillColor = (m_button == 1) ? m_state->color2 : m_state->color1;
    PaintObjects::SetOutlineFill(style, shape.kind, m_state->outline, m_state->fill);
    style.width = m_state->StrokeWidth();
    return shape;
}

void CCanvasView::InvalidatePreview()
{
    if (m_preview)
    {
        CRect bounds = PaintObjects::Bounds(*m_preview);
        bounds.InflateRect(1, 1);   // 확대 시 경계 픽셀 반올림 여유
        InvalidateImageRect(bounds);
    }
}

// ---------------------------------------------------------------------------
// 채우기, 색 선택

void CCanvasView::FillAt(CPoint image, int button)
{
    const COLORREF color = (button == 1) ? m_state->color1 : m_state->color2;

    // 객체 위를 누르면 비트맵 대신 그 객체의 해당 부분 색을 바꾼다.
    ObjectPart part = ObjectPart::None;
    if (const ObjectId target = FillTargetAt(image, part); target != kNoObject)
    {
        PaintObject changed = *std::as_const(*m_doc).FindObject(target);
        // 그림 조각은 누른 곳과 이어진 같은 색 픽셀을 칠하고, 나머지는 그 부분의 색을 바꾼다.
        const bool recolored = part == ObjectPart::Pixels ? PaintObjects::FillPixels(changed, image, color)
                                                          : PaintObjects::SetPartColor(changed, part, color);
        if (!recolored)
            return;   // 이미 같은 색
        m_doc->PushUndo();
        *m_doc->FindObject(target) = std::move(changed);
        Invalidate(FALSE);
        Notify(kRefreshAll);
        return;
    }

    if (!InsideImage(image))
        return;

    // 영역은 화면에 보이는 그림(비트맵 + 객체)으로 정하고 비트맵에만 칠한다.
    // 그래서 자국 객체나 도형으로 둘러싼 곳을 누르면 그 안만 칠해진다.
    m_doc->PushUndo();
    if (!ImageOps::FloodFillFrom(m_doc->Image(), m_doc->Composite(), image.x, image.y, color))
    {
        m_doc->DiscardLastUndo();   // 같은 색이라 바뀐 것이 없음
        return;
    }
    Invalidate(FALSE);
    Notify(kRefreshAll);
}

void CCanvasView::PickColor(CPoint image, int button)
{
    const COLORREF color = ImageOps::GetPixelColor(m_doc->Composite(), image.x, image.y);
    if (color == CLR_INVALID)
        return;

    (button == 1 ? m_state->color1 : m_state->color2) = color;
    // 색을 고른 뒤 이전 도구로 돌아간다.
    m_state->tool = (m_state->prevTool == Tool::Picker) ? Tool::Pencil : m_state->prevTool;
    Notify(kRefreshAll);
}

// ---------------------------------------------------------------------------
// 선택 영역

void CCanvasView::BeginSelect(CPoint image)
{
    if (m_hasSelection && m_selRect.PtInRect(image))
    {
        if (!m_float)
            Lift();
        m_dragOffset = image - m_selRect.TopLeft();
        m_moveOrigin = m_selRect.TopLeft();
        StartCapture(Action::MovingSelection, 1);
        return;
    }

    // 객체 위를 누르면 맨 위 객체를 선택하고, 그대로 끌면 옮긴다.
    const ObjectId hit = ObjectAt(image);
    if (hit != kNoObject)
    {
        ClearSelection(true);
        SetSelectedObject(hit);
        BeginMoveObject(image);
        return;
    }

    // 빈 곳: 객체 선택을 풀고 픽셀 선택 영역을 시작한다.
    SetSelectedObject(kNoObject);
    ClearSelection(true);
    m_selStart = CPoint(std::clamp(static_cast<int>(image.x), 0, m_doc->Width()),
        std::clamp(static_cast<int>(image.y), 0, m_doc->Height()));
    m_selRect = CRect(m_selStart, m_selStart);
    StartCapture(Action::Selecting, 1);
}

// ---------------------------------------------------------------------------
// 객체 선택, 이동

const PaintObject* CCanvasView::SelectedObject() const
{
    if (m_selectedObject == kNoObject)
        return nullptr;
    // 읽기 전용으로 찾는다(수정용 FindObject는 합성 이미지를 다시 만들게 한다).
    return std::as_const(*m_doc).FindObject(m_selectedObject);
}

int CCanvasView::HitTolerance() const
{
    // 화면에서 4px 안쪽이면 맞은 것으로 본다. 확대할수록 이미지 픽셀 기준 허용 범위는 줄어든다.
    return (std::max)(1, static_cast<int>(std::lround(S(4) / Zoom())));
}

ObjectId CCanvasView::ObjectAt(CPoint image) const
{
    return m_doc->HitTestObject(image, HitTolerance());
}

ObjectId CCanvasView::FillTargetAt(CPoint image, ObjectPart& part) const
{
    // 1차: 눈에 보이는 부분(윤곽선, 채운 안쪽, 글자) 중 맨 위
    // 2차: 그 아래가 비어 있는 도형의 안쪽이면 그 도형 (안쪽을 누르면 배경 전체가 칠해지는 것을 막는다)
    const auto& objects = m_doc->Objects();
    const int tolerance = HitTolerance();
    for (const bool emptyInterior : { false, true })
    {
        for (auto it = objects.rbegin(); it != objects.rend(); ++it)
        {
            part = PaintObjects::PartAt(*it, image, tolerance, emptyInterior);
            if (part != ObjectPart::None)
                return it->id;
        }
    }
    part = ObjectPart::None;
    return kNoObject;
}

void CCanvasView::BakeObjectsIn(const CRect& rect)
{
    m_doc->MergeObjects(m_doc->ObjectsIntersecting(rect));
}

bool CCanvasView::IsTextObject(ObjectId id) const
{
    const PaintObject* object = std::as_const(*m_doc).FindObject(id);
    return object && std::holds_alternative<TextObject>(object->data);
}

void CCanvasView::SetSelectedObject(ObjectId id)
{
    if (id == m_selectedObject)
        return;
    m_selectedObject = id;
    m_nudgeStateId = 0;
    Invalidate(FALSE);
    Notify(kRefreshAll);   // 삭제 버튼, 상태 표시줄
}

void CCanvasView::BeginMoveObject(CPoint image)
{
    m_objectDragStart = image;
    m_objectMoved = CSize(0, 0);
    m_objectMovePushed = false;
    StartCapture(Action::MovingObject, 1);
}

void CCanvasView::UpdateMoveObject(CPoint image)
{
    const CSize target = image - m_objectDragStart;
    if (target == m_objectMoved)
        return;

    // 실제로 움직이기 시작할 때 한 번만 기록한다. 클릭만 하면 기록이 남지 않는다.
    if (!m_objectMovePushed)
    {
        m_doc->PushUndo();
        m_objectMovePushed = true;
    }
    if (PaintObject* object = m_doc->FindObject(m_selectedObject))
    {
        PaintObjects::Offset(*object, target - m_objectMoved);
        m_objectMoved = target;
        Invalidate(FALSE);
    }
}

void CCanvasView::NudgeSelectedObject(CSize delta)
{
    if (!SelectedObject())
        return;

    // 방향키를 누르고 있는 동안(그 사이 다른 변경이 없으면) 한 기록으로 묶는다.
    if (m_doc->StateId() != m_nudgeStateId)
        m_doc->PushUndo();
    PaintObjects::Offset(*m_doc->FindObject(m_selectedObject), delta);
    m_nudgeStateId = m_doc->StateId();
    Invalidate(FALSE);
    Notify(kRefreshAll);
}

// ---------------------------------------------------------------------------
// 객체 크기 조절

CRect CCanvasView::ShapeFrameView(const ShapeObject& shape) const
{
    // 상자의 오른쪽/아래 픽셀까지 감싸도록 1을 더한다.
    const CRect box = PaintObjects::ShapeBox(shape);
    return ImageToView(CRect(box.left, box.top, box.right + 1, box.bottom + 1));
}

std::vector<std::pair<ResizeHandle, CPoint>> CCanvasView::ObjectHandleCenters() const
{
    std::vector<std::pair<ResizeHandle, CPoint>> centers;
    const PaintObject* object = SelectedObject();
    if (!object || m_state->tool != Tool::Select)
        return centers;
    const ShapeObject* shape = std::get_if<ShapeObject>(&object->data);
    if (!shape)
        return centers;

    const CRect f = ShapeFrameView(*shape);
    const int cx = (f.left + f.right) / 2;
    const int cy = (f.top + f.bottom) / 2;
    const int half = static_cast<int>(std::lround(Zoom() / 2));   // 선 끝점은 픽셀 가운데
    for (ResizeHandle handle : PaintObjects::ResizeHandles(*object))
    {
        CPoint c;
        switch (handle)
        {
        case ResizeHandle::TopLeft:     c = f.TopLeft(); break;
        case ResizeHandle::Top:         c = CPoint(cx, f.top); break;
        case ResizeHandle::TopRight:    c = CPoint(f.right, f.top); break;
        case ResizeHandle::Right:       c = CPoint(f.right, cy); break;
        case ResizeHandle::BottomRight: c = f.BottomRight(); break;
        case ResizeHandle::Bottom:      c = CPoint(cx, f.bottom); break;
        case ResizeHandle::BottomLeft:  c = CPoint(f.left, f.bottom); break;
        case ResizeHandle::Left:        c = CPoint(f.left, cy); break;
        case ResizeHandle::Start:       c = ImageToView(shape->p0) + CSize(half, half); break;
        case ResizeHandle::End:         c = ImageToView(shape->p1) + CSize(half, half); break;
        default: continue;
        }
        centers.emplace_back(handle, c);
    }
    return centers;
}

CRect CCanvasView::ObjectHandleRect(CPoint center) const
{
    const int r = S(4);
    return CRect(center.x - r, center.y - r, center.x + r + 1, center.y + r + 1);
}

ResizeHandle CCanvasView::ObjectHandleAt(CPoint view) const
{
    for (const auto& handle : ObjectHandleCenters())
    {
        CRect r = ObjectHandleRect(handle.second);
        r.InflateRect(S(2), S(2));   // 잡기 쉽게 조금 넓게 판정
        if (r.PtInRect(view))
            return handle.first;
    }
    return ResizeHandle::None;
}

LPCTSTR CCanvasView::ObjectHandleCursor(ResizeHandle handle) const
{
    switch (handle)
    {
    case ResizeHandle::TopLeft:
    case ResizeHandle::BottomRight: return IDC_SIZENWSE;
    case ResizeHandle::TopRight:
    case ResizeHandle::BottomLeft:  return IDC_SIZENESW;
    case ResizeHandle::Left:
    case ResizeHandle::Right:       return IDC_SIZEWE;
    case ResizeHandle::Top:
    case ResizeHandle::Bottom:      return IDC_SIZENS;
    default:
        break;
    }

    // 선 끝점: 선 방향에 맞는 화살표
    const PaintObject* object = SelectedObject();
    const ShapeObject* shape = object ? std::get_if<ShapeObject>(&object->data) : nullptr;
    if (!shape)
        return IDC_SIZEALL;
    const int dx = shape->p1.x - shape->p0.x;
    const int dy = shape->p1.y - shape->p0.y;
    if (std::abs(dy) * 5 < std::abs(dx) * 2)   // 약 22도 미만
        return IDC_SIZEWE;
    if (std::abs(dx) * 5 < std::abs(dy) * 2)
        return IDC_SIZENS;
    return (dx > 0) == (dy > 0) ? IDC_SIZENWSE : IDC_SIZENESW;
}

void CCanvasView::BeginResizeObject(ResizeHandle handle, CPoint view)
{
    const PaintObject* object = SelectedObject();
    const ShapeObject* shape = object ? std::get_if<ShapeObject>(&object->data) : nullptr;
    if (!shape)
        return;

    // 핸들이 가리키는 좌표와 누른 점의 차이를 기억해, 누르는 순간 크기가 튀지 않게 한다.
    const CPoint image = ViewToImage(view);
    CPoint anchor = image;
    const CRect box = PaintObjects::ShapeBox(*shape);
    switch (handle)
    {
    case ResizeHandle::Start:       anchor = shape->p0; break;
    case ResizeHandle::End:         anchor = shape->p1; break;
    case ResizeHandle::TopLeft:     anchor = box.TopLeft(); break;
    case ResizeHandle::Top:         anchor.y = box.top; break;
    case ResizeHandle::TopRight:    anchor = CPoint(box.right, box.top); break;
    case ResizeHandle::Right:       anchor.x = box.right; break;
    case ResizeHandle::BottomRight: anchor = box.BottomRight(); break;
    case ResizeHandle::Bottom:      anchor.y = box.bottom; break;
    case ResizeHandle::BottomLeft:  anchor = CPoint(box.left, box.bottom); break;
    case ResizeHandle::Left:        anchor.x = box.left; break;
    default: break;
    }

    m_resizeOriginal = *object;
    m_objectHandle = handle;
    m_resizeGrabOffset = anchor - image;
    m_objectMovePushed = false;
    StartCapture(Action::ResizingObject, 1);
}

void CCanvasView::UpdateResizeObject(CPoint image)
{
    const PaintObject* current = SelectedObject();
    if (!current || !m_resizeOriginal)
        return;

    // 사본에서 먼저 계산해 바뀔 때만 문서를 고친다(합성 이미지를 쓸데없이 다시 만들지 않게).
    PaintObject resized = *current;
    const bool keepRatio = GetKeyState(VK_SHIFT) < 0;   // 도형은 비율, 선은 각도 유지
    if (!PaintObjects::Resize(resized, *m_resizeOriginal, m_objectHandle, image + m_resizeGrabOffset, keepRatio))
        return;

    // 실제로 바뀌기 시작할 때 한 번만 기록한다. 핸들을 누르기만 하면 기록이 남지 않는다.
    if (!m_objectMovePushed)
    {
        m_doc->PushUndo();
        m_objectMovePushed = true;
    }
    *m_doc->FindObject(m_selectedObject) = std::move(resized);
    Invalidate(FALSE);
    Notify(kRefreshStatus);
}

void CCanvasView::Lift()
{
    // 선택 범위와 겹치는 객체를 먼저 비트맵에 굳힌 뒤, 선택한 부분을 떼어 내고 원래 자리는 색 2로 채운다.
    // 기록 하나에 굳히기와 떼어 내기가 같이 들어가므로 실행 취소 한 번에 객체까지 돌아온다.
    m_doc->PushUndo();
    BakeObjectsIn(m_selRect);
    ImageOps::ImagePtr piece = ImageOps::CopyRect(m_doc->Image(), m_selRect, m_state->color2);
    if (!piece)
    {
        m_doc->DiscardLastUndo();   // 굳힌 객체도 되돌린다.
        return;
    }
    ImageOps::FillRect(m_doc->Image(), m_selRect, m_state->color2);
    m_float = std::move(piece);
    Notify(kRefreshAll);
}

CImage* CCanvasView::LiftSelection()
{
    if (!m_hasSelection)
        return nullptr;
    if (!m_float)
        Lift();
    return m_float.get();
}

void CCanvasView::ReplaceFloating(ImageOps::ImagePtr image)
{
    if (!image)
        return;
    m_float = std::move(image);
    m_selRect = CRect(m_selRect.TopLeft(), CSize(m_float->GetWidth(), m_float->GetHeight()));
    m_hasSelection = true;
    Invalidate(FALSE);
    Notify(kRefreshAll);
}

void CCanvasView::ClearSelection(bool commit)
{
    if (!m_hasSelection && !m_float)
        return;

    if (m_float && commit)
        ImageOps::Blit(m_doc->Image(), *m_float, m_selRect.left, m_selRect.top);

    m_float.reset();
    m_hasSelection = false;
    Invalidate(FALSE);
    Notify(kRefreshAll);
}

void CCanvasView::SelectAll()
{
    CommitText();
    ClearSelection(true);
    m_selRect = CRect(0, 0, m_doc->Width(), m_doc->Height());
    m_hasSelection = true;
    Invalidate(FALSE);
    Notify(kRefreshAll);
}

void CCanvasView::DeleteSelection()
{
    if (HasObjectSelection())
    {
        m_doc->PushUndo();
        m_doc->RemoveObject(m_selectedObject);
        SetSelectedObject(kNoObject);
        return;
    }

    if (!m_hasSelection)
        return;

    if (m_float)
    {
        m_float.reset();   // 들어 올릴 때 이미 원래 자리를 채웠다.
    }
    else
    {
        // 들어 올릴 때와 같이 겹치는 객체를 굳힌 뒤 지운다.
        m_doc->PushUndo();
        BakeObjectsIn(m_selRect);
        ImageOps::FillRect(m_doc->Image(), m_selRect, m_state->color2);
    }
    m_hasSelection = false;
    Invalidate(FALSE);
    Notify(kRefreshAll);
}

void CCanvasView::ApplyStateToSelectedObject(StyleProperty property)
{
    // 텍스트 편집 중이면 편집 중인 글자에 적용한다. 문서에는 확정할 때 한 번에 들어간다.
    if (IsTextEditing())
    {
        if (PaintObjects::ApplyStyle(m_textDraft, property, *m_state))
            UpdateTextEditFont();
        return;
    }

    const PaintObject* selected = SelectedObject();
    if (!selected)
        return;

    // 사본에 먼저 적용해 보고, 실제로 바뀔 때만 기록을 남기고 문서를 고친다.
    PaintObject changed = *selected;
    if (!PaintObjects::ApplyStyle(changed, property, *m_state))
        return;

    m_doc->PushUndo();
    *m_doc->FindObject(m_selectedObject) = std::move(changed);
    Invalidate(FALSE);
    Notify(kRefreshAll);   // 제목의 수정 표시, 상태 표시줄(두께가 바뀌면 경계 크기도 바뀜)
}

void CCanvasView::MergeObjects(const std::vector<ObjectId>& ids)
{
    // 병합할 객체가 하나도 없으면 기록도 남기지 않는다.
    const bool any = std::any_of(ids.begin(), ids.end(),
        [this](ObjectId id) { return m_doc->ObjectOrder(id) >= 0; });
    if (!any)
        return;

    m_doc->PushUndo();
    m_doc->MergeObjects(ids);
    SetSelectedObject(kNoObject);
    Invalidate(FALSE);
    Notify(kRefreshAll);
}

bool CCanvasView::HasObjects() const
{
    return !m_doc->Objects().empty();
}

void CCanvasView::MergeAllObjects()
{
    MergeObjects(m_doc->ObjectIds());
}

void CCanvasView::MergeSelectedObject()
{
    if (HasObjectSelection())
        MergeObjects({ m_selectedObject });
}

bool CCanvasView::CanBringSelectedObjectToFront() const
{
    const int order = HasObjectSelection() ? m_doc->ObjectOrder(m_selectedObject) : -1;
    return order >= 0 && order < static_cast<int>(m_doc->Objects().size()) - 1;
}

bool CCanvasView::CanSendSelectedObjectToBack() const
{
    return HasObjectSelection() && m_doc->ObjectOrder(m_selectedObject) > 0;
}

void CCanvasView::BringSelectedObjectToFront()
{
    if (!CanBringSelectedObjectToFront())
        return;
    m_doc->PushUndo();
    m_doc->MoveObjectToFront(m_selectedObject);
    Invalidate(FALSE);
    Notify(kRefreshAll);
}

void CCanvasView::SendSelectedObjectToBack()
{
    if (!CanSendSelectedObjectToBack())
        return;
    m_doc->PushUndo();
    m_doc->MoveObjectToBack(m_selectedObject);
    Invalidate(FALSE);
    Notify(kRefreshAll);
}

void CCanvasView::TransformSelectedObject(FlipRotate op)
{
    if (!HasObjectSelection())
        return;
    m_doc->PushUndo();
    PaintObjects::TransformInPlace(*m_doc->FindObject(m_selectedObject), op);
    Invalidate(FALSE);
    Notify(kRefreshAll);   // 90도 돌리면 상태 표시줄의 크기도 바뀐다.
}

bool CCanvasView::CopySelection()
{
    if (!m_hasSelection)
        return false;

    if (m_float)
        return ImageOps::CopyToClipboard(m_hWnd, *m_float);

    ImageOps::ImagePtr piece = ImageOps::CopyRect(m_doc->Composite(), m_selRect, ImageOps::kWhite);
    return piece && ImageOps::CopyToClipboard(m_hWnd, *piece);
}

bool CCanvasView::PasteImage(ImageOps::ImagePtr image)
{
    if (!image)
        return false;

    CommitText();
    ClearSelection(true);

    const int w = image->GetWidth();
    const int h = image->GetHeight();

    // 붙여넣을 그림이 도화지보다 크면 도화지를 늘린다.
    m_doc->PushUndo();
    if (w > m_doc->Width() || h > m_doc->Height())
    {
        ImageOps::ImagePtr larger = ImageOps::ResizeCanvas(m_doc->Image(),
            (std::max)(w, m_doc->Width()), (std::max)(h, m_doc->Height()), ImageOps::kWhite);
        if (!larger)
        {
            m_doc->DiscardLastUndo();
            return false;
        }
        m_doc->ReplaceImage(std::move(larger));
        UpdateScrollBars();
    }

    // 현재 보이는 영역의 왼쪽 위에 놓는다.
    const CPoint visible = ViewToImage(CPoint(0, 0));
    const CPoint topLeft(std::clamp(static_cast<int>(visible.x), 0, m_doc->Width() - w),
        std::clamp(static_cast<int>(visible.y), 0, m_doc->Height() - h));

    m_float = std::move(image);
    m_selRect = CRect(topLeft, CSize(w, h));
    m_hasSelection = true;
    Invalidate(FALSE);
    Notify(kRefreshAll);
    return true;
}

bool CCanvasView::CropToSelection()
{
    if (!m_hasSelection)
        return false;

    // 자르면 좌표 원점이 바뀌어 객체가 어긋나므로 남은 객체를 모두 굳힌다.
    ImageOps::ImagePtr cropped;
    if (m_float)
    {
        // 들어 올릴 때 기록을 남겼고 선택 범위의 객체는 이미 굳혔다. 떠 있는 조각만 남기므로
        // 나머지 객체는 잘려 나가지만, 같은 기록 안이라 실행 취소하면 함께 돌아온다.
        m_doc->MergeObjects(m_doc->ObjectIds());
        cropped = std::move(m_float);
    }
    else
    {
        m_doc->PushUndo();
        m_doc->MergeObjects(m_doc->ObjectIds());
        CRect area;
        area.IntersectRect(m_selRect, CRect(0, 0, m_doc->Width(), m_doc->Height()));
        cropped = ImageOps::CopyRect(m_doc->Image(), area, ImageOps::kWhite);
        if (!cropped)
            m_doc->DiscardLastUndo();   // 굳힌 객체도 되돌린다.
    }
    if (!cropped)
        return false;

    m_doc->ReplaceImage(std::move(cropped));
    m_hasSelection = false;
    OnDocumentChanged(true);
    Notify(kRefreshAll);
    return true;
}

void CCanvasView::ShowContextMenu(CPoint view)
{
    const UINT selFlag = m_hasSelection ? MF_ENABLED : MF_GRAYED;
    const UINT pasteFlag = ImageOps::ClipboardHasImage() ? MF_ENABLED : MF_GRAYED;

    CMenu menu;
    menu.CreatePopupMenu();
    menu.AppendMenu(MF_STRING | selFlag, IDM_EDIT_CUT, _T("잘라내기(&T)"));
    menu.AppendMenu(MF_STRING | selFlag, IDM_EDIT_COPY, _T("복사(&C)"));
    menu.AppendMenu(MF_STRING | pasteFlag, IDM_EDIT_PASTE, _T("붙여넣기(&P)"));
    menu.AppendMenu(MF_SEPARATOR);
    menu.AppendMenu(MF_STRING, IDM_EDIT_SELECT_ALL, _T("모두 선택(&A)"));
    menu.AppendMenu(MF_STRING | ((m_hasSelection || HasObjectSelection()) ? MF_ENABLED : MF_GRAYED), IDM_EDIT_DELETE, _T("삭제(&D)"));
    menu.AppendMenu(MF_STRING | selFlag, IDM_IMAGE_CROP, _T("자르기(&R)"));
    menu.AppendMenu(MF_SEPARATOR);
    menu.AppendMenu(MF_STRING, IDM_ROTATE_RIGHT, _T("오른쪽으로 90도 회전"));
    menu.AppendMenu(MF_STRING, IDM_ROTATE_LEFT, _T("왼쪽으로 90도 회전"));
    menu.AppendMenu(MF_STRING, IDM_FLIP_H, _T("가로로 대칭 이동"));
    menu.AppendMenu(MF_STRING, IDM_FLIP_V, _T("세로로 대칭 이동"));
    menu.AppendMenu(MF_STRING, IDM_IMAGE_INVERT, _T("색 반전"));
    menu.AppendMenu(MF_SEPARATOR);
    const auto flag = [](bool enabled) { return MF_STRING | (enabled ? MF_ENABLED : MF_GRAYED); };
    menu.AppendMenu(flag(CanBringSelectedObjectToFront()), IDM_OBJECT_TO_FRONT, _T("맨 앞으로 가져오기(&F)"));
    menu.AppendMenu(flag(CanSendSelectedObjectToBack()), IDM_OBJECT_TO_BACK, _T("맨 뒤로 보내기(&B)"));
    CMenu objectTransform;
    objectTransform.CreatePopupMenu();
    objectTransform.AppendMenu(MF_STRING, IDM_OBJECT_ROTATE_RIGHT, _T("오른쪽으로 90도 회전(&T)"));
    objectTransform.AppendMenu(MF_STRING, IDM_OBJECT_ROTATE_LEFT, _T("왼쪽으로 90도 회전(&L)"));
    objectTransform.AppendMenu(MF_STRING, IDM_OBJECT_ROTATE_180, _T("180도 회전(&8)"));
    objectTransform.AppendMenu(MF_STRING, IDM_OBJECT_FLIP_H, _T("가로로 대칭 이동(&H)"));
    objectTransform.AppendMenu(MF_STRING, IDM_OBJECT_FLIP_V, _T("세로로 대칭 이동(&V)"));
    menu.AppendMenu(MF_POPUP | (HasObjectSelection() ? MF_ENABLED : MF_GRAYED),
        reinterpret_cast<UINT_PTR>(objectTransform.Detach()), _T("객체 회전/대칭(&J)"));
    menu.AppendMenu(flag(HasObjectSelection()), IDM_OBJECT_MERGE_SELECTED, _T("선택한 객체 병합(&M)"));
    menu.AppendMenu(flag(HasObjects()), IDM_OBJECT_MERGE_ALL, _T("객체 병합(&O)"));

    ClientToScreen(&view);
    const UINT command = menu.TrackPopupMenu(TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RETURNCMD | TPM_RIGHTBUTTON,
        view.x, view.y, this);
    if (command)
        GetParent()->SendMessage(WM_COMMAND, MAKEWPARAM(command, 0), 0);
}

void CCanvasView::OnKeyDown(UINT nChar, UINT nRepCnt, UINT nFlags)
{
    // 방향키로 선택한 객체를 1픽셀씩 옮긴다.
    if (HasObjectSelection() && m_action == Action::None)
    {
        CSize delta(0, 0);
        switch (nChar)
        {
        case VK_LEFT:  delta.cx = -1; break;
        case VK_RIGHT: delta.cx = 1; break;
        case VK_UP:    delta.cy = -1; break;
        case VK_DOWN:  delta.cy = 1; break;
        default: break;
        }
        if (delta != CSize(0, 0))
        {
            NudgeSelectedObject(delta);
            return;
        }
    }

    // 방향키로 선택 영역을 1픽셀씩 옮긴다.
    if (m_hasSelection && m_action == Action::None)
    {
        CPoint delta(0, 0);
        switch (nChar)
        {
        case VK_LEFT:  delta.x = -1; break;
        case VK_RIGHT: delta.x = 1; break;
        case VK_UP:    delta.y = -1; break;
        case VK_DOWN:  delta.y = 1; break;
        default: break;
        }
        if (delta != CPoint(0, 0))
        {
            if (!m_float)
                Lift();
            m_selRect.OffsetRect(delta);
            Invalidate(FALSE);
            Notify(kRefreshStatus);
            return;
        }
    }
    CWnd::OnKeyDown(nChar, nRepCnt, nFlags);
}

UINT CCanvasView::OnGetDlgCode()
{
    return DLGC_WANTARROWS | DLGC_WANTCHARS;
}

// ---------------------------------------------------------------------------
// 텍스트

void CCanvasView::BeginText(CPoint image)
{
    // 새 텍스트는 지금 리본의 글꼴과 색 1로 쓴다.
    TextObject text;
    text.origin = image;
    text.font = m_state->font;
    text.color = m_state->color1;
    m_textDraft = PaintObject{ kNoObject, std::move(text) };
    OpenTextEdit();
}

void CCanvasView::EditTextObject(ObjectId id)
{
    const PaintObject* object = std::as_const(*m_doc).FindObject(id);
    if (!object || !std::holds_alternative<TextObject>(object->data))
        return;

    // 객체의 내용, 글꼴, 색 그대로 편집 창을 연다. 편집하는 동안 원래 글자는 숨긴다.
    m_textDraft = *object;
    SetSelectedObject(kNoObject);
    m_doc->SetHiddenObject(id);
    OpenTextEdit();
}

void CCanvasView::OpenTextEdit()
{
    m_textEdit.Create(WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_AUTOHSCROLL | ES_AUTOVSCROLL | ES_WANTRETURN,
        CRect(0, 0, 1, 1), this, IDC_TEXT_EDIT);
    m_textEdit.SetMargins(0, 0);
    UpdateTextEditFont();

    const CString& text = TextDraft().text;
    m_textEdit.SetWindowText(text);           // 다시 편집이면 기존 내용 (EN_CHANGE로 상자 크기도 맞춘다)
    m_textEdit.SetSel(text.GetLength(), text.GetLength());
    UpdateTextRect(text);
    m_textEdit.SetFocus();
    Invalidate(FALSE);
    Notify(kRefreshAll);
}

void CCanvasView::UpdateTextEditFont()
{
    if (!IsTextEditing())
        return;
    // 편집 창 글꼴은 확대 배율만큼 키워서 결과와 같은 크기로 보이게 한다.
    LOGFONT lf = TextDraft().font;
    lf.lfHeight = static_cast<LONG>(std::lround(lf.lfHeight * Zoom()));
    if (lf.lfHeight == 0)
        lf.lfHeight = -1;
    m_editFont.DeleteObject();
    m_editFont.CreateFontIndirect(&lf);
    m_textEdit.SetFont(&m_editFont);

    CString text;
    m_textEdit.GetWindowText(text);
    UpdateTextRect(text);
    m_textEdit.Invalidate();
}

void CCanvasView::UpdateTextRect(const CString& text)
{
    // 입력한 글자에 맞춰 상자 크기를 늘린다.
    const LOGFONTW& font = TextDraft().font;
    const CSize measured = TextRender::Measure(font, text);
    const int lineHeight = TextRender::LineHeight(font);
    const int width = (std::max)((std::max)(80, lineHeight * 5), static_cast<int>(measured.cx) + lineHeight);
    const int height = (std::max)(lineHeight, static_cast<int>(measured.cy));
    m_textRect = CRect(TextDraft().origin, CSize(width, height));
    PositionTextEdit();
    Invalidate(FALSE);
}

void CCanvasView::PositionTextEdit()
{
    if (IsTextEditing())
        m_textEdit.MoveWindow(ImageToView(m_textRect));
}

void CCanvasView::OnTextChanged()
{
    CString text;
    m_textEdit.GetWindowText(text);
    UpdateTextRect(text);
}

bool CCanvasView::IsTextEditFocused() const
{
    return IsTextEditing() && ::GetFocus() == m_textEdit.GetSafeHwnd();
}

void CCanvasView::CloseTextEdit()
{
    m_textEdit.DestroyWindow();
    m_editFont.DeleteObject();
    m_doc->SetHiddenObject(kNoObject);
    SetFocus();
    Invalidate(FALSE);
    Notify(kRefreshAll);
}

void CCanvasView::CommitText()
{
    if (!IsTextEditing())
        return;

    TextObject& draft = TextDraft();
    m_textEdit.GetWindowText(draft.text);
    const ObjectId id = m_textDraft.id;

    if (id == kNoObject)
    {
        // 새 텍스트: 비어 있으면 아무것도 남기지 않는다.
        if (!draft.text.IsEmpty())
        {
            m_doc->PushUndo();
            m_doc->AddObject(draft);
        }
    }
    else if (const PaintObject* original = std::as_const(*m_doc).FindObject(id))
    {
        // 다시 편집: 내용을 다 지우면 객체를 지우고, 바뀐 게 없으면 기록을 남기지 않는다.
        const TextObject& before = std::get<TextObject>(original->data);
        const bool changed = draft.text != before.text || draft.color != before.color ||
            std::memcmp(&draft.font, &before.font, sizeof(LOGFONTW)) != 0;
        if (draft.text.IsEmpty())
        {
            m_doc->PushUndo();
            m_doc->RemoveObject(id);
        }
        else if (changed)
        {
            m_doc->PushUndo();
            *m_doc->FindObject(id) = m_textDraft;
        }
    }

    CloseTextEdit();
}

void CCanvasView::CancelText()
{
    if (IsTextEditing())
        CloseTextEdit();
}

HBRUSH CCanvasView::OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor)
{
    if (pWnd->GetSafeHwnd() == m_textEdit.GetSafeHwnd())
    {
        pDC->SetTextColor(TextDraft().color);   // 다시 편집이면 객체의 색
        pDC->SetBkColor(RGB(255, 255, 255));
        return static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH));
    }
    return CWnd::OnCtlColor(pDC, pWnd, nCtlColor);
}

// ---------------------------------------------------------------------------
// 외부에서 부르는 동작

void CCanvasView::CommitPending()
{
    if (m_action != Action::None)
        FinishAction();
    CommitText();
    ClearSelection(true);
}

void CCanvasView::CancelInteraction()
{
    if (m_action != Action::None)
        CancelAction();
    else if (IsTextEditing())
        CommitText();
    else if (m_hasSelection)
        ClearSelection(true);
    else if (HasObjectSelection())
        SetSelectedObject(kNoObject);
}

bool CCanvasView::GetCursorImagePos(CPoint& pos) const
{
    if (!m_mouseInside || !InsideImage(m_hoverImage))
        return false;
    pos = m_hoverImage;
    return true;
}

bool CCanvasView::GetSelectionSize(CSize& size) const
{
    if (const PaintObject* object = SelectedObject())
    {
        size = PaintObjects::Bounds(*object).Size();
        return true;
    }
    if (!m_hasSelection && m_action != Action::Selecting)
        return false;
    size = m_selRect.Size();
    return true;
}

void CCanvasView::OnToolChanged()
{
    if (m_state->tool != Tool::Select)
        SetSelectedObject(kNoObject);
    Invalidate(FALSE);
}

void CCanvasView::OnStateChanged()
{
    if (IsTextEditing())
    {
        // 새 텍스트는 리본의 글꼴과 색 1을 그대로 따라간다.
        // 다시 편집 중인 객체는 ApplyStateToSelectedObject로 바뀐 속성만 받는다.
        if (m_textDraft.id == kNoObject)
        {
            TextDraft().font = m_state->font;
            TextDraft().color = m_state->color1;
        }
        UpdateTextEditFont();   // 확대 배율이 바뀌었을 수도 있다.
    }
    Invalidate(FALSE);
}

void CCanvasView::OnDocumentChanged(bool resetScroll)
{
    if (m_action != Action::None)
    {
        m_action = Action::None;
        m_preview.reset();   // 그리던 도형/자국
        m_erasedObjects.clear();
        KillTimer(kAirbrushTimer);
        if (GetCapture() == this)
            ReleaseCapture();
    }
    CancelText();   // 보통은 문서를 바꾸기 전에 확정되어 있다. 남아 있으면 숨긴 객체 표시를 되돌린다.
    m_float.reset();
    m_hasSelection = false;
    m_nudgeStateId = 0;   // 되돌린 뒤의 방향키 이동은 새 기록으로 남긴다.
    if (resetScroll)
        m_scrollX = m_scrollY = 0;
    UpdateScrollBars();
    Invalidate(FALSE);
}
