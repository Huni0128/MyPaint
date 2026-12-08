#include "pch.h"
#include "MyPaint.h"
#include "MyPaintDlg.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

BEGIN_MESSAGE_MAP(CMyPaintDlg, CDialog)
    ON_WM_PAINT()
    ON_WM_LBUTTONDOWN()
    ON_WM_MOUSEMOVE()
    ON_WM_LBUTTONUP()
    ON_BN_CLICKED(IDC_BTN_BRUSH, &CMyPaintDlg::OnBnClickedBtnBrush)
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

void CMyPaintDlg::OnBnClickedBtnBrush()
{
    m_tool = Tool::Brush;
}

void CMyPaintDlg::OnLButtonDown(UINT nFlags, CPoint point)
{
    if (m_tool == Tool::Brush && point.y >= kCanvasTop)
    {
        m_drawing = true;
        m_prev = CPoint(point.x, point.y - kCanvasTop);   // 화면 좌표 → 도화지 좌표
        SetCapture();                     // 창 밖으로 나가도 마우스 추적
    }
    CDialog::OnLButtonDown(nFlags, point);
}

void CMyPaintDlg::OnMouseMove(UINT nFlags, CPoint point)
{
    if (m_drawing)
    {
        CPoint cur(point.x, point.y - kCanvasTop);

        CDC* pDC = CDC::FromHandle(m_canvas.GetDC());
        CPen pen(PS_SOLID, m_width, m_color);
        CPen* pOld = pDC->SelectObject(&pen);
        pDC->MoveTo(m_prev);
        pDC->LineTo(cur);
        pDC->SelectObject(pOld);
        m_canvas.ReleaseDC();

        m_prev = cur;
        InvalidateRect(CRect(0, kCanvasTop, m_canvas.GetWidth(),
            kCanvasTop + m_canvas.GetHeight()), FALSE);
    }
    CDialog::OnMouseMove(nFlags, point);
}

void CMyPaintDlg::OnLButtonUp(UINT nFlags, CPoint point)
{
    if (m_drawing)
    {
        m_drawing = false;
        ReleaseCapture();
    }
    CDialog::OnLButtonUp(nFlags, point);
}