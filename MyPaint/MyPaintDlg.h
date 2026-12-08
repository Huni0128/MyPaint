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

    DECLARE_MESSAGE_MAP()

private:
    HICON m_hIcon = nullptr;
    CImage m_canvas; // 도화지
};
