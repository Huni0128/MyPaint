#include "pch.h"
#include "ToolRibbon.h"
#include "Shapes.h"
#include "Resource.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

namespace
{
// Windows 그림판 기본 팔레트 20색
const COLORREF kPalette[20] = {
    RGB(0, 0, 0),       RGB(127, 127, 127), RGB(136, 0, 21),    RGB(237, 28, 36),   RGB(255, 127, 39),
    RGB(255, 242, 0),   RGB(34, 177, 76),   RGB(0, 162, 232),   RGB(63, 72, 204),   RGB(163, 73, 164),
    RGB(255, 255, 255), RGB(195, 195, 195), RGB(185, 122, 87),  RGB(255, 174, 201), RGB(255, 201, 14),
    RGB(239, 228, 176), RGB(181, 230, 29),  RGB(153, 217, 234), RGB(112, 146, 190), RGB(200, 191, 231),
};

const COLORREF kRibbonBack = RGB(249, 250, 251);
const COLORREF kSeparator = RGB(222, 224, 228);
const COLORREF kGroupText = RGB(100, 100, 100);

// Segoe Fluent Icons(Windows 11) / Segoe MDL2 Assets(Windows 10) 글리프 코드
constexpr wchar_t kGlyphUndo = 0xE7A7;
constexpr wchar_t kGlyphRedo = 0xE7A6;
constexpr wchar_t kGlyphPaste = 0xE77F;
constexpr wchar_t kGlyphCut = 0xE8C6;
constexpr wchar_t kGlyphCopy = 0xE8C8;
constexpr wchar_t kGlyphSelect = 0xE8B3;
constexpr wchar_t kGlyphCrop = 0xE7A8;
constexpr wchar_t kGlyphResize = 0xE740;
constexpr wchar_t kGlyphRotate = 0xE7AD;
constexpr wchar_t kGlyphPencil = 0xE70F;
constexpr wchar_t kGlyphEraser = 0xE75C;
constexpr wchar_t kGlyphZoom = 0xE71E;
constexpr wchar_t kGlyphBrush = 0xE771;

int CALLBACK FontExistsProc(const LOGFONT*, const TEXTMETRIC*, DWORD, LPARAM lParam)
{
    *reinterpret_cast<bool*>(lParam) = true;
    return 0;
}

bool FontExists(LPCWSTR face)
{
    LOGFONT lf{};
    lf.lfCharSet = DEFAULT_CHARSET;
    wcscpy_s(lf.lfFaceName, face);
    bool found = false;
    HDC dc = ::GetDC(nullptr);
    EnumFontFamiliesEx(dc, &lf, FontExistsProc, reinterpret_cast<LPARAM>(&found), 0);
    ::ReleaseDC(nullptr, dc);
    return found;
}

COLORREF HueColor(double hue)
{
    // 채도, 명도가 최대인 HSV → RGB
    const double h = std::fmod(hue, 360.0) / 60.0;
    const double x = 1.0 - std::abs(std::fmod(h, 2.0) - 1.0);
    double r = 0, g = 0, b = 0;
    switch (static_cast<int>(h))
    {
    case 0: r = 1; g = x; break;
    case 1: r = x; g = 1; break;
    case 2: g = 1; b = x; break;
    case 3: g = x; b = 1; break;
    case 4: r = x; b = 1; break;
    default: r = 1; b = x; break;
    }
    return RGB(static_cast<int>(r * 255), static_cast<int>(g * 255), static_cast<int>(b * 255));
}
}

BEGIN_MESSAGE_MAP(CToolRibbon, CWnd)
    ON_WM_PAINT()
    ON_WM_ERASEBKGND()
    ON_WM_MOUSEMOVE()
    ON_WM_MOUSELEAVE()
    ON_WM_LBUTTONDOWN()
    ON_WM_LBUTTONUP()
    ON_WM_RBUTTONUP()
END_MESSAGE_MAP()

BOOL CToolRibbon::Create(CWnd* parent, UINT id, const PaintState* state)
{
    m_state = state;
    m_iconFace = FontExists(L"Segoe Fluent Icons") ? L"Segoe Fluent Icons" : L"Segoe MDL2 Assets";

    LPCTSTR className = AfxRegisterWndClass(0, ::LoadCursor(nullptr, IDC_ARROW), nullptr);
    if (!CWnd::Create(className, _T("Ribbon"), WS_CHILD | WS_VISIBLE, CRect(0, 0, 0, 0), parent, id))
        return FALSE;

    m_tips.Create(this, TTS_ALWAYSTIP | TTS_NOPREFIX);
    m_tips.SetMaxTipWidth(400);
    m_tips.Activate(TRUE);

    CreateFonts();
    Layout();
    return TRUE;
}

void CToolRibbon::SetQueries(Query isEnabled, Query isChecked)
{
    m_isEnabled = std::move(isEnabled);
    m_isChecked = std::move(isChecked);
}

void CToolRibbon::SetDpi(int dpi)
{
    m_dpi = dpi;
    CreateFonts();
    Layout();
    Invalidate(FALSE);
}

void CToolRibbon::CreateFonts()
{
    auto make = [this](CFont& font, int height, int weight, LPCTSTR face)
    {
        font.DeleteObject();
        font.CreateFont(-S(height), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, face);
    };
    make(m_textFont, 12, FW_NORMAL, _T("맑은 고딕"));
    make(m_groupFont, 11, FW_NORMAL, _T("맑은 고딕"));
    make(m_iconFont, 16, FW_NORMAL, m_iconFace);
    make(m_iconFontBig, 24, FW_NORMAL, m_iconFace);
    make(m_letterFont, 19, FW_BOLD, _T("Segoe UI"));
}

// ---------------------------------------------------------------------------
// 배치

void CToolRibbon::Layout()
{
    m_items.clear();
    m_groups.clear();

    const int top = S(6);
    const int bigW = S(52);
    const int bigH = S(72);
    const int btn = S(30);
    const int row1 = top + S(2);
    const int row2 = top + S(38);
    int x = S(8);

    auto beginGroup = [&](LPCTSTR label) { m_groups.push_back({ label, x, x }); };
    auto endGroup = [&](int right)
    {
        m_groups.back().right = right;
        x = right + S(14);
    };
    auto add = [&](UINT id, Kind kind, const CRect& rect, LPCTSTR tip, LPCTSTR label = _T(""), int data = 0)
    {
        m_items.push_back({ id, kind, rect, tip, label, data });
    };
    auto box = [](int l, int t, int w, int h) { return CRect(l, t, l + w, t + h); };

    // 기록
    beginGroup(_T("기록"));
    add(IDM_EDIT_UNDO, Kind::Small, box(x, row1, btn, btn), _T("실행 취소 (Ctrl+Z)"));
    add(IDM_EDIT_REDO, Kind::Small, box(x, row2, btn, btn), _T("다시 실행 (Ctrl+Y)"));
    endGroup(x + btn);

    // 클립보드
    beginGroup(_T("클립보드"));
    add(IDM_EDIT_PASTE, Kind::Big, box(x, top, bigW, bigH), _T("붙여넣기 (Ctrl+V)"), _T("붙여넣기"));
    add(IDM_EDIT_CUT, Kind::Small, box(x + bigW + S(4), row1, btn, btn), _T("잘라내기 (Ctrl+X)"));
    add(IDM_EDIT_COPY, Kind::Small, box(x + bigW + S(4), row2, btn, btn), _T("복사 (Ctrl+C)"));
    endGroup(x + bigW + S(4) + btn);

    // 이미지
    beginGroup(_T("이미지"));
    add(IDM_TOOL_SELECT, Kind::Big, box(x, top, bigW, bigH), _T("선택\n드래그해서 영역을 고르고 옮깁니다."), _T("선택"));
    {
        const int c1 = x + bigW + S(4);
        const int c2 = c1 + btn + S(4);
        add(IDM_IMAGE_CROP, Kind::Small, box(c1, row1, btn, btn), _T("자르기 (Ctrl+Shift+X)"));
        add(IDM_IMAGE_RESIZE, Kind::Small, box(c1, row2, btn, btn), _T("크기 조정 (Ctrl+W)"));
        add(IDM_DD_ROTATE, Kind::SmallDropdown, box(c2, row1, btn, btn), _T("회전 및 대칭 이동"));
        add(IDM_IMAGE_INVERT, Kind::Small, box(c2, row2, btn, btn), _T("색 반전 (Ctrl+Shift+I)"));
        endGroup(c2 + btn);
    }

    // 도구
    beginGroup(_T("도구"));
    {
        const UINT ids[6] = { IDM_TOOL_PENCIL, IDM_TOOL_FILL, IDM_TOOL_TEXT,
                              IDM_TOOL_ERASER, IDM_TOOL_PICKER, IDM_TOOL_MAGNIFIER };
        LPCTSTR tips[6] = {
            _T("연필\n선택한 크기로 자유롭게 그립니다."),
            _T("채우기\n같은 색으로 이어진 영역을 칠합니다."),
            _T("텍스트\n도화지를 눌러 글자를 입력합니다. 글꼴은 [도구] 메뉴에서 바꿉니다."),
            _T("지우개\n색 2로 지웁니다."),
            _T("색 선택\n왼쪽 클릭은 색 1, 오른쪽 클릭은 색 2로 가져옵니다."),
            _T("돋보기\n왼쪽 클릭으로 확대, 오른쪽 클릭으로 축소합니다."),
        };
        for (int i = 0; i < 6; ++i)
        {
            const int col = i % 3;
            const int row = i / 3;
            add(ids[i], Kind::Small, box(x + col * (btn + S(4)), row ? row2 : row1, btn, btn), tips[i]);
        }
        endGroup(x + 3 * btn + 2 * S(4));
    }

    // 브러시
    beginGroup(_T("브러시"));
    add(IDM_DD_BRUSH, Kind::BigDropdown, box(x, top, S(56), bigH), _T("브러시 종류"), _T("브러시"));
    endGroup(x + S(56));

    // 도형
    beginGroup(_T("도형"));
    {
        static LPCTSTR shapeNames[static_cast<int>(ShapeKind::Count)] = {
            _T("선"), _T("타원"), _T("사각형"), _T("둥근 사각형"), _T("삼각형"), _T("직각 삼각형"),
            _T("마름모"), _T("오각형"), _T("육각형"), _T("화살표"), _T("별"), _T("하트"),
        };
        const int cell = S(24);
        const int step = S(26);
        for (int i = 0; i < static_cast<int>(ShapeKind::Count); ++i)
        {
            CString tip;
            tip.Format(_T("%s\nShift를 누른 채 그리면 정비율로 그립니다."), shapeNames[i]);
            add(IDM_SHAPE_FIRST + i, Kind::Shape, box(x + (i % 4) * step, top + S(1) + (i / 4) * step, cell, cell), tip);
        }
        const int c = x + 4 * step + S(6);
        add(IDM_DD_OUTLINE, Kind::WideDropdown, box(c, row1 + S(2), S(84), S(26)), _T("도형 윤곽선 (색 1)"), _T("윤곽선"));
        add(IDM_DD_FILL, Kind::WideDropdown, box(c, row2 + S(2), S(84), S(26)), _T("도형 채우기 (색 2)"), _T("채우기"));
        endGroup(c + S(84));
    }

    // 크기
    beginGroup(_T("크기"));
    add(IDM_DD_SIZE, Kind::BigDropdown, box(x, top, bigW, bigH), _T("선 굵기"), _T("크기"));
    endGroup(x + bigW);

    // 색
    beginGroup(_T("색"));
    {
        const int slotW = S(44);
        add(IDM_COLOR1, Kind::ColorSlot, box(x, top, slotW, bigH),
            _T("색 1 (전경색)\n연필, 브러시, 도형 윤곽선에 쓰입니다."), _T("색 1"), 1);
        add(IDM_COLOR2, Kind::ColorSlot, box(x + slotW + S(4), top, slotW, bigH),
            _T("색 2 (배경색)\n지우개와 도형 채우기에 쓰입니다."), _T("색 2"), 2);

        const int px = x + 2 * slotW + S(14);
        const int cell = S(20);
        const int step = S(22);
        for (int i = 0; i < 20; ++i)
            add(0, Kind::Palette, box(px + (i % 10) * step, top + S(3) + (i / 10) * step, cell, cell), _T(""), _T(""), i);
        for (int i = 0; i < kCustomColorCount; ++i)
            add(0, Kind::CustomColor, box(px + i * step, top + S(3) + 2 * step, cell, cell), _T(""), _T(""), i);

        const int ex = px + 10 * step + S(6);
        add(IDM_EDIT_COLORS, Kind::Big, box(ex, top, bigW, bigH), _T("색 편집\n원하는 색을 직접 고릅니다."), _T("색 편집"));
        endGroup(ex + bigW);
    }

    RebuildTooltips();
}

void CToolRibbon::RebuildTooltips()
{
    if (!m_tips.GetSafeHwnd())
        return;

    for (int i = 0; i < m_tipCount; ++i)
        m_tips.DelTool(this, i + 1);

    for (size_t i = 0; i < m_items.size(); ++i)
    {
        if (!m_items[i].tip.IsEmpty())
            m_tips.AddTool(this, m_items[i].tip, m_items[i].rect, i + 1);
    }
    m_tipCount = static_cast<int>(m_items.size());
}

BOOL CToolRibbon::PreTranslateMessage(MSG* pMsg)
{
    if (m_tips.GetSafeHwnd())
        m_tips.RelayEvent(pMsg);
    return CWnd::PreTranslateMessage(pMsg);
}

// ---------------------------------------------------------------------------
// 상태

int CToolRibbon::HitTest(CPoint point) const
{
    for (size_t i = 0; i < m_items.size(); ++i)
    {
        if (m_items[i].rect.PtInRect(point))
            return static_cast<int>(i);
    }
    return -1;
}

bool CToolRibbon::IsEnabled(const Item& item) const
{
    if (item.id == 0 || !m_isEnabled)
        return true;
    return m_isEnabled(item.id);
}

bool CToolRibbon::IsChecked(const Item& item) const
{
    if (item.id == 0 || !m_isChecked)
        return false;
    return m_isChecked(item.id);
}

COLORREF CToolRibbon::SwatchColor(const Item& item) const
{
    switch (item.kind)
    {
    case Kind::Palette:     return kPalette[item.data];
    case Kind::CustomColor: return m_state->customColors[item.data];
    case Kind::ColorSlot:   return item.data == 1 ? m_state->color1 : m_state->color2;
    default:                return CLR_INVALID;
    }
}

// ---------------------------------------------------------------------------
// 그리기

BOOL CToolRibbon::OnEraseBkgnd(CDC* /*pDC*/)
{
    return TRUE;
}

void CToolRibbon::OnPaint()
{
    CPaintDC paintDC(this);
    CRect client;
    GetClientRect(&client);

    CDC dc;
    dc.CreateCompatibleDC(&paintDC);
    CBitmap buffer;
    buffer.CreateCompatibleBitmap(&paintDC, client.Width(), client.Height());
    CBitmap* oldBitmap = dc.SelectObject(&buffer);

    dc.FillSolidRect(client, kRibbonBack);
    dc.FillSolidRect(0, client.bottom - 1, client.Width(), 1, kSeparator);
    dc.SetBkMode(TRANSPARENT);

    // 그룹 이름과 구분선
    CFont* oldFont = dc.SelectObject(&m_groupFont);
    dc.SetTextColor(kGroupText);
    const int labelTop = S(82);
    for (size_t i = 0; i < m_groups.size(); ++i)
    {
        const Group& g = m_groups[i];
        CRect labelRect(g.left - S(6), labelTop, g.right + S(6), client.bottom - S(4));
        dc.DrawText(g.label, labelRect, DT_CENTER | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
        if (i + 1 < m_groups.size())
        {
            const int sx = (g.right + m_groups[i + 1].left) / 2;
            dc.FillSolidRect(sx, S(8), 1, client.bottom - S(16), kSeparator);
        }
    }
    dc.SelectObject(oldFont);

    for (size_t i = 0; i < m_items.size(); ++i)
        DrawItem(dc, static_cast<int>(i));

    paintDC.BitBlt(0, 0, client.Width(), client.Height(), &dc, 0, 0, SRCCOPY);
    dc.SelectObject(oldBitmap);
}

void CToolRibbon::DrawItem(CDC& dc, int index)
{
    const Item& item = m_items[index];
    const bool enabled = IsEnabled(item);
    const bool checked = IsChecked(item);
    const bool hover = (index == m_hover) && enabled;
    const bool pressed = hover && (index == m_pressed);

    // 팔레트 칸
    if (item.kind == Kind::Palette || item.kind == Kind::CustomColor)
    {
        const COLORREF color = SwatchColor(item);
        const COLORREF border = hover ? RGB(0, 95, 184) : (color == CLR_INVALID ? RGB(214, 214, 214) : RGB(160, 160, 160));
        dc.FillSolidRect(item.rect, border);
        CRect inner = item.rect;
        inner.DeflateRect(1, 1);
        dc.FillSolidRect(inner, color == CLR_INVALID ? RGB(255, 255, 255) : color);
        return;
    }

    // 배경
    COLORREF back = CLR_INVALID;
    COLORREF border = CLR_INVALID;
    if (pressed)
        back = RGB(204, 216, 232);
    else if (checked)
    {
        back = hover ? RGB(202, 222, 246) : RGB(216, 231, 249);
        border = RGB(130, 172, 228);
    }
    else if (hover)
        back = RGB(233, 237, 242);

    if (back != CLR_INVALID)
    {
        CBrush brush(back);
        CPen pen(PS_SOLID, 1, border == CLR_INVALID ? back : border);
        CBrush* oldBrush = dc.SelectObject(&brush);
        CPen* oldPen = dc.SelectObject(&pen);
        dc.RoundRect(item.rect, CPoint(S(6), S(6)));
        dc.SelectObject(oldPen);
        dc.SelectObject(oldBrush);
    }

    const COLORREF fg = enabled ? RGB(32, 32, 32) : RGB(168, 168, 168);
    const CRect& r = item.rect;

    switch (item.kind)
    {
    case Kind::Small:
    case Kind::Shape:
        DrawIcon(dc, item, r, fg);
        break;

    case Kind::SmallDropdown:
    {
        CRect icon = r;
        icon.right -= S(5);
        DrawIcon(dc, item, icon, fg);
        DrawChevron(dc, CPoint(r.right - S(6), r.bottom - S(7)), fg);
        break;
    }

    case Kind::Big:
    case Kind::BigDropdown:
    case Kind::ColorSlot:
    {
        DrawIcon(dc, item, CRect(r.left, r.top + S(4), r.right, r.top + S(40)), fg);
        CFont* oldFont = dc.SelectObject(&m_textFont);
        dc.SetTextColor(fg);
        CRect label(r.left, r.top + S(40), r.right, r.top + S(58));
        dc.DrawText(item.label, label, DT_CENTER | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
        dc.SelectObject(oldFont);
        if (item.kind == Kind::BigDropdown)
            DrawChevron(dc, CPoint(r.CenterPoint().x, r.top + S(64)), fg);
        break;
    }

    case Kind::WideDropdown:
    {
        DrawIcon(dc, item, CRect(r.left + S(4), r.top, r.left + S(24), r.bottom), fg);
        CFont* oldFont = dc.SelectObject(&m_textFont);
        dc.SetTextColor(fg);
        CRect label(r.left + S(28), r.top, r.right - S(14), r.bottom);
        dc.DrawText(item.label, label, DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
        dc.SelectObject(oldFont);
        DrawChevron(dc, CPoint(r.right - S(9), r.CenterPoint().y), fg);
        break;
    }

    default:
        break;
    }
}

void CToolRibbon::DrawGlyph(CDC& dc, const CRect& box, wchar_t glyph, CFont& font, COLORREF color)
{
    CFont* oldFont = dc.SelectObject(&font);
    dc.SetTextColor(color);
    CRect r = box;
    const wchar_t text[2] = { glyph, 0 };
    dc.DrawText(text, 1, r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    dc.SelectObject(oldFont);
}

void CToolRibbon::DrawChevron(CDC& dc, CPoint c, COLORREF color)
{
    CPen pen(PS_SOLID, 1, color);
    CPen* old = dc.SelectObject(&pen);
    const int d = S(3);
    dc.MoveTo(c.x - d, c.y - d / 2);
    dc.LineTo(c.x, c.y + d / 2 + 1);
    dc.LineTo(c.x + d + 1, c.y - d / 2 - 1);
    dc.SelectObject(old);
}

void CToolRibbon::DrawIcon(CDC& dc, const Item& item, const CRect& box, COLORREF fg)
{
    const bool big = item.kind == Kind::Big || item.kind == Kind::BigDropdown;
    CFont& glyphFont = big ? m_iconFontBig : m_iconFont;
    const CPoint c = box.CenterPoint();
    auto P = [&](int dx, int dy) { return CPoint(c.x + S(dx), c.y + S(dy)); };

    // 도형 갤러리
    if (item.id >= IDM_SHAPE_FIRST && item.id < IDM_SHAPE_FIRST + static_cast<UINT>(ShapeKind::Count))
    {
        CPen pen(PS_SOLID, 1, fg);
        CPen* oldPen = dc.SelectObject(&pen);
        CGdiObject* oldBrush = dc.SelectStockObject(NULL_BRUSH);
        CRect r = box;
        r.DeflateRect(S(5), S(5));
        Shapes::Draw(dc, static_cast<ShapeKind>(item.id - IDM_SHAPE_FIRST), CPoint(r.left, r.top), CPoint(r.right - 1, r.bottom - 1));
        dc.SelectObject(oldBrush);
        dc.SelectObject(oldPen);
        return;
    }

    switch (item.id)
    {
    case IDM_EDIT_UNDO:     DrawGlyph(dc, box, kGlyphUndo, glyphFont, fg); break;
    case IDM_EDIT_REDO:     DrawGlyph(dc, box, kGlyphRedo, glyphFont, fg); break;
    case IDM_EDIT_PASTE:    DrawGlyph(dc, box, kGlyphPaste, glyphFont, fg); break;
    case IDM_EDIT_CUT:      DrawGlyph(dc, box, kGlyphCut, glyphFont, fg); break;
    case IDM_EDIT_COPY:     DrawGlyph(dc, box, kGlyphCopy, glyphFont, fg); break;
    case IDM_TOOL_SELECT:   DrawGlyph(dc, box, kGlyphSelect, glyphFont, fg); break;
    case IDM_IMAGE_CROP:    DrawGlyph(dc, box, kGlyphCrop, glyphFont, fg); break;
    case IDM_IMAGE_RESIZE:  DrawGlyph(dc, box, kGlyphResize, glyphFont, fg); break;
    case IDM_DD_ROTATE:     DrawGlyph(dc, box, kGlyphRotate, glyphFont, fg); break;
    case IDM_TOOL_PENCIL:   DrawGlyph(dc, box, kGlyphPencil, glyphFont, fg); break;
    case IDM_TOOL_ERASER:   DrawGlyph(dc, box, kGlyphEraser, glyphFont, fg); break;
    case IDM_TOOL_MAGNIFIER: DrawGlyph(dc, box, kGlyphZoom, glyphFont, fg); break;
    case IDM_DD_BRUSH:      DrawGlyph(dc, box, kGlyphBrush, glyphFont, fg); break;
    case IDM_TOOL_TEXT:     DrawGlyph(dc, box, L'A', m_letterFont, fg); break;

    case IDM_IMAGE_INVERT:
    {
        // 왼쪽 반이 칠해진 원
        CPen pen(PS_SOLID, 1, fg);
        CBrush brush(fg);
        CPen* oldPen = dc.SelectObject(&pen);
        CGdiObject* oldBrush = dc.SelectStockObject(NULL_BRUSH);
        const CRect circle(P(-7, -7), P(8, 8));
        dc.Ellipse(circle);
        dc.SelectObject(&brush);
        dc.Chord(circle, CPoint(c.x, circle.top), CPoint(c.x, circle.bottom));
        dc.SelectObject(oldBrush);
        dc.SelectObject(oldPen);
        break;
    }

    case IDM_TOOL_FILL:
    {
        // 기울어진 페인트 통과 떨어지는 물방울(색 1)
        CPen pen(PS_SOLID, (std::max)(1, S(1)), fg);
        CPen* oldPen = dc.SelectObject(&pen);
        CGdiObject* oldBrush = dc.SelectStockObject(NULL_BRUSH);
        const CPoint bucket[] = { P(-8, -1), P(-1, -8), P(6, -1), P(-1, 6) };
        dc.Polygon(bucket, 4);
        dc.MoveTo(P(-4, -5));
        dc.LineTo(P(-7, -8));
        CBrush drop(m_state->color1);
        dc.SelectObject(&drop);
        dc.Ellipse(CRect(P(5, 2), P(10, 8)));
        dc.SelectObject(oldBrush);
        dc.SelectObject(oldPen);
        break;
    }

    case IDM_TOOL_PICKER:
    {
        // 스포이트
        CPen thick(PS_SOLID, (std::max)(2, S(2)), fg);
        CPen* oldPen = dc.SelectObject(&thick);
        dc.MoveTo(P(-7, 7));
        dc.LineTo(P(2, -2));
        CBrush brush(fg);
        CBrush* oldBrush = dc.SelectObject(&brush);
        dc.Ellipse(CRect(P(1, -8), P(8, -1)));
        dc.SelectObject(oldBrush);
        dc.SelectObject(oldPen);
        break;
    }

    case IDM_DD_SIZE:
    {
        const int thickness[] = { 1, 2, 4, 6 };
        int y = c.y - S(10);
        for (int t : thickness)
        {
            const int h = (std::max)(1, S(t));
            dc.FillSolidRect(c.x - S(14), y, S(28), h, fg);
            y += h + S(3);
        }
        break;
    }

    case IDM_DD_OUTLINE:
    {
        CRect sq(P(-6, -6), P(7, 7));
        if (m_state->outline)
        {
            CPen pen(PS_SOLID, (std::max)(2, S(2)), m_state->color1);
            CPen* oldPen = dc.SelectObject(&pen);
            CGdiObject* oldBrush = dc.SelectStockObject(NULL_BRUSH);
            dc.Rectangle(sq);
            dc.SelectObject(oldBrush);
            dc.SelectObject(oldPen);
        }
        else
        {
            CPen pen(PS_DOT, 1, RGB(150, 150, 150));
            CPen* oldPen = dc.SelectObject(&pen);
            CGdiObject* oldBrush = dc.SelectStockObject(NULL_BRUSH);
            dc.Rectangle(sq);
            dc.SelectObject(oldBrush);
            dc.SelectObject(oldPen);
        }
        break;
    }

    case IDM_DD_FILL:
    {
        CRect sq(P(-6, -6), P(7, 7));
        CPen pen(PS_SOLID, 1, RGB(150, 150, 150));
        CPen* oldPen = dc.SelectObject(&pen);
        if (m_state->fill)
        {
            CBrush brush(m_state->color2);
            CBrush* oldBrush = dc.SelectObject(&brush);
            dc.Rectangle(sq);
            dc.SelectObject(oldBrush);
        }
        else
        {
            CGdiObject* oldBrush = dc.SelectStockObject(NULL_BRUSH);
            dc.Rectangle(sq);
            dc.MoveTo(sq.left, sq.bottom - 1);
            dc.LineTo(sq.right - 1, sq.top);
            dc.SelectObject(oldBrush);
        }
        dc.SelectObject(oldPen);
        break;
    }

    case IDM_COLOR1:
    case IDM_COLOR2:
    {
        const int half = S(14);
        CRect sq(c.x - half, c.y - half, c.x + half, c.y + half);
        dc.FillSolidRect(sq, RGB(128, 128, 128));
        sq.DeflateRect(1, 1);
        dc.FillSolidRect(sq, RGB(255, 255, 255));
        sq.DeflateRect(1, 1);
        dc.FillSolidRect(sq, SwatchColor(item));
        break;
    }

    case IDM_EDIT_COLORS:
    {
        // 색상환
        const int radius = S(14);
        const CRect circle(c.x - radius, c.y - radius, c.x + radius, c.y + radius);
        CGdiObject* oldPen = dc.SelectStockObject(NULL_PEN);
        const int slices = 12;
        for (int i = 0; i < slices; ++i)
        {
            const double a0 = 2 * 3.14159265358979 * i / slices;
            const double a1 = 2 * 3.14159265358979 * (i + 1) / slices;
            CBrush brush(HueColor(360.0 * i / slices));
            CBrush* oldBrush = dc.SelectObject(&brush);
            // Pie는 시작점에서 끝점까지 반시계 방향으로 그린다.
            const CPoint p0(c.x + static_cast<int>(radius * std::cos(a0)), c.y - static_cast<int>(radius * std::sin(a0)));
            const CPoint p1(c.x + static_cast<int>(radius * std::cos(a1)), c.y - static_cast<int>(radius * std::sin(a1)));
            dc.Pie(circle, p0, p1);
            dc.SelectObject(oldBrush);
        }
        CBrush white(RGB(255, 255, 255));
        CBrush* oldBrush = dc.SelectObject(&white);
        const int inner = S(5);
        dc.Ellipse(c.x - inner, c.y - inner, c.x + inner, c.y + inner);
        dc.SelectObject(oldBrush);
        dc.SelectObject(oldPen);
        break;
    }

    default:
        break;
    }
}

// ---------------------------------------------------------------------------
// 마우스

void CToolRibbon::OnMouseMove(UINT nFlags, CPoint point)
{
    if (!m_trackingLeave)
    {
        TRACKMOUSEEVENT tme{ sizeof(tme), TME_LEAVE, m_hWnd, 0 };
        m_trackingLeave = TrackMouseEvent(&tme) != FALSE;
    }

    const int hit = HitTest(point);
    if (hit != m_hover)
    {
        m_hover = hit;
        Invalidate(FALSE);
    }
    CWnd::OnMouseMove(nFlags, point);
}

void CToolRibbon::OnMouseLeave()
{
    m_trackingLeave = false;
    if (m_hover != -1)
    {
        m_hover = -1;
        Invalidate(FALSE);
    }
}

void CToolRibbon::OnLButtonDown(UINT nFlags, CPoint point)
{
    m_pressed = HitTest(point);
    if (m_pressed >= 0)
    {
        SetCapture();
        Invalidate(FALSE);
    }
    CWnd::OnLButtonDown(nFlags, point);
}

void CToolRibbon::OnLButtonUp(UINT nFlags, CPoint point)
{
    const int pressed = m_pressed;
    m_pressed = -1;
    if (GetCapture() == this)
        ReleaseCapture();
    Invalidate(FALSE);

    if (pressed >= 0 && HitTest(point) == pressed && IsEnabled(m_items[pressed]))
        Activate(pressed);
    CWnd::OnLButtonUp(nFlags, point);
}

void CToolRibbon::OnRButtonUp(UINT nFlags, CPoint point)
{
    // 팔레트를 오른쪽 클릭하면 색 2로 지정
    const int hit = HitTest(point);
    if (hit >= 0)
    {
        const Item& item = m_items[hit];
        if (item.kind == Kind::Palette || item.kind == Kind::CustomColor)
        {
            const COLORREF color = SwatchColor(item);
            if (color != CLR_INVALID)
                GetParent()->SendMessage(WM_APP_PALETTE, color, 1);
            return;
        }
    }
    CWnd::OnRButtonUp(nFlags, point);
}

void CToolRibbon::Activate(int index)
{
    const Item& item = m_items[index];
    switch (item.kind)
    {
    case Kind::Palette:
    case Kind::CustomColor:
    {
        const COLORREF color = SwatchColor(item);
        if (color != CLR_INVALID)
            GetParent()->SendMessage(WM_APP_PALETTE, color, 0);
        else
            SendCommand(IDM_EDIT_COLORS);   // 빈 칸을 누르면 색 편집 창
        break;
    }
    case Kind::BigDropdown:
    case Kind::SmallDropdown:
    case Kind::WideDropdown:
        ShowDropdown(item);
        break;
    default:
        SendCommand(item.id);
        break;
    }
}

void CToolRibbon::ShowDropdown(const Item& item)
{
    CMenu menu;
    menu.CreatePopupMenu();

    auto addRadio = [&](UINT id, LPCTSTR text, bool checked)
    {
        menu.AppendMenu(MF_STRING | (checked ? MF_CHECKED : MF_UNCHECKED), id, text);
    };

    switch (item.id)
    {
    case IDM_DD_ROTATE:
        menu.AppendMenu(MF_STRING, IDM_ROTATE_RIGHT, _T("오른쪽으로 90도 회전"));
        menu.AppendMenu(MF_STRING, IDM_ROTATE_LEFT, _T("왼쪽으로 90도 회전"));
        menu.AppendMenu(MF_STRING, IDM_ROTATE_180, _T("180도 회전"));
        menu.AppendMenu(MF_SEPARATOR);
        menu.AppendMenu(MF_STRING, IDM_FLIP_H, _T("가로로 대칭 이동"));
        menu.AppendMenu(MF_STRING, IDM_FLIP_V, _T("세로로 대칭 이동"));
        break;

    case IDM_DD_BRUSH:
    {
        LPCTSTR names[] = { _T("브러시"), _T("캘리그라피 펜"), _T("에어브러시") };
        for (int i = 0; i < static_cast<int>(BrushKind::Count); ++i)
        {
            const bool checked = m_state->tool == Tool::Brush && static_cast<int>(m_state->brush) == i;
            addRadio(IDM_BRUSH_FIRST + i, names[i], checked);
        }
        break;
    }

    case IDM_DD_SIZE:
        for (int i = 0; i < kSizeCount; ++i)
        {
            CString text;
            text.Format(_T("%d px"), kSizes[i]);
            addRadio(IDM_SIZE_FIRST + i, text, m_state->sizeIndex == i);
        }
        break;

    case IDM_DD_OUTLINE:
        addRadio(IDM_OUTLINE_NONE, _T("윤곽선 없음"), !m_state->outline);
        addRadio(IDM_OUTLINE_SOLID, _T("단색 (색 1)"), m_state->outline);
        break;

    case IDM_DD_FILL:
        addRadio(IDM_FILL_NONE, _T("채우기 없음"), !m_state->fill);
        addRadio(IDM_FILL_SOLID, _T("단색 (색 2)"), m_state->fill);
        break;

    default:
        return;
    }

    CPoint pt(item.rect.left, item.rect.bottom);
    ClientToScreen(&pt);
    const UINT command = menu.TrackPopupMenu(TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RETURNCMD, pt.x, pt.y, this);
    if (command)
        SendCommand(command);
}

void CToolRibbon::SendCommand(UINT id)
{
    GetParent()->SendMessage(WM_COMMAND, MAKEWPARAM(id, 0), 0);
}
