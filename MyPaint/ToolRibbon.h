#pragma once
#include "PaintTypes.h"

// Windows 그림판 리본을 흉내 낸 도구 막대. 모든 항목을 직접 그린다.
// 버튼을 누르면 부모에 WM_COMMAND(메뉴와 같은 ID)를 보낸다.
class CToolRibbon : public CWnd
{
public:
    using Query = std::function<bool(UINT)>;

    BOOL Create(CWnd* parent, UINT id, const PaintState* state);
    void SetQueries(Query isEnabled, Query isChecked);
    void SetDpi(int dpi);
    int GetIdealHeight() const { return S(kHeight); }

protected:
    BOOL PreTranslateMessage(MSG* pMsg) override;

    afx_msg void OnPaint();
    afx_msg BOOL OnEraseBkgnd(CDC* pDC);
    afx_msg void OnMouseMove(UINT nFlags, CPoint point);
    afx_msg void OnMouseLeave();
    afx_msg void OnLButtonDown(UINT nFlags, CPoint point);
    afx_msg void OnLButtonUp(UINT nFlags, CPoint point);
    afx_msg void OnRButtonUp(UINT nFlags, CPoint point);
    DECLARE_MESSAGE_MAP()

private:
    enum class Kind
    {
        Small,          // 아이콘만 있는 작은 버튼
        Big,            // 아이콘 + 이름
        BigDropdown,    // 아이콘 + 이름 + 펼침 화살표
        SmallDropdown,  // 작은 버튼 + 펼침 화살표
        WideDropdown,   // 이름이 옆에 붙는 펼침 버튼
        Shape,          // 도형 갤러리 칸
        ColorSlot,      // 색 1 / 색 2
        Palette,        // 기본 색
        CustomColor,    // 사용자 지정 색
    };

    struct Item
    {
        UINT id;
        Kind kind;
        CRect rect;
        CString tip;
        CString label;
        int data;
    };

    struct Group
    {
        CString label;
        int left;
        int right;
    };

    static constexpr int kHeight = 106;

    int S(int value) const { return MulDiv(value, m_dpi, 96); }
    void CreateFonts();
    void Layout();
    void RebuildTooltips();
    int HitTest(CPoint point) const;
    bool IsEnabled(const Item& item) const;
    bool IsChecked(const Item& item) const;
    COLORREF SwatchColor(const Item& item) const;

    void DrawItem(CDC& dc, int index);
    void DrawIcon(CDC& dc, const Item& item, const CRect& box, COLORREF fg);
    void DrawGlyph(CDC& dc, const CRect& box, wchar_t glyph, CFont& font, COLORREF color);
    void DrawChevron(CDC& dc, CPoint center, COLORREF color);

    void Activate(int index);
    void ShowDropdown(const Item& item);
    void SendCommand(UINT id);

    const PaintState* m_state = nullptr;
    Query m_isEnabled;
    Query m_isChecked;

    std::vector<Item> m_items;
    std::vector<Group> m_groups;
    int m_dpi = 96;
    int m_hover = -1;
    int m_pressed = -1;
    bool m_trackingLeave = false;

    CString m_iconFace;
    CFont m_textFont;
    CFont m_groupFont;
    CFont m_iconFont;
    CFont m_iconFontBig;
    CFont m_letterFont;

    CToolTipCtrl m_tips;
    int m_tipCount = 0;
};
