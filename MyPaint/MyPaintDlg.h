#pragma once
#include <atlimage.h>

class CMyPaintDlg : public CDialog
{
public:
    explicit CMyPaintDlg(CWnd* pParent = nullptr);

#ifdef AFX_DESIGN_TIME
    enum { IDD = IDD_MYPAINT_DIALOG };
#endif

protected:
    void DoDataExchange(CDataExchange* pDX) override;

    BOOL OnInitDialog() override;
    
    afx_msg void OnPaint();
    afx_msg void OnLButtonDown(UINT nFlags, CPoint point);
    afx_msg void OnMouseMove(UINT nFlags, CPoint point);
    afx_msg void OnLButtonUp(UINT nFlags, CPoint point);
    afx_msg void OnBnClickedBtnBrush();

    DECLARE_MESSAGE_MAP()

private:
    enum class Tool { None, Brush };
    static const int kCanvasTop = 0;

    HICON m_hIcon = nullptr;
    CImage m_canvas; // 도화지

	Tool m_tool = Tool::None;
	bool m_drawing = false;
    CPoint m_prev;
	COLORREF m_color = RGB(0, 0, 0);
	int m_width = 3;
};
