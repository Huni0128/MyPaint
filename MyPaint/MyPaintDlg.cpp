#include "pch.h"
#include "MyPaint.h"
#include "MyPaintDlg.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

BEGIN_MESSAGE_MAP(CMyPaintDlg, CDialog)
    ON_WM_PAINT()
END_MESSAGE_MAP()

CMyPaintDlg::CMyPaintDlg(CWnd* pParent) : CDialog(IDD_MYPAINT_DIALOG, pParent)
{
    m_hIcon = AfxGetApp()->LoadStandardIcon(IDI_APPLICATION);
}

void CMyPaintDlg::DoDataExchange(CDataExchange* pDX)
{
    CDialog::DoDataExchange(pDX);
}

BOOL CMyPaintDlg::OnInitDialog()
{
    CDialog::OnInitDialog();

    SetIcon(m_hIcon, TRUE);
    SetIcon(m_hIcon, FALSE);

    // 클라이언트 영역 크기의 도화지를 만들고 흰색으로 채움
    CRect rc;
    GetClientRect(&rc);
    m_canvas.Create(rc.Width(), rc.Height(), 24);

    CDC* pDC = CDC::FromHandle(m_canvas.GetDC());
    pDC->FillSolidRect(0, 0, rc.Width(), rc.Height(), RGB(255, 255, 255));
    m_canvas.ReleaseDC();     // GetDC 했으면 반드시 ReleaseDC

    return TRUE;
}

void CMyPaintDlg::OnPaint()
{
    CPaintDC dc(this);
    m_canvas.Draw(dc, 0, 0);  // 도화지를 화면에 출력
}
