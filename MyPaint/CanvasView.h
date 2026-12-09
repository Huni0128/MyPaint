#pragma once
#include "PaintTypes.h"
#include "ImageOps.h"
#include "PaintObject.h"

class PaintDocument;

// 도화지를 확대/스크롤해서 보여 주고 마우스로 그리는 자식 창
class CCanvasView : public CWnd
{
public:
    BOOL Create(CWnd* parent, UINT id, PaintDocument* doc, PaintState* state);
    void SetDpi(int dpi);

    // 상태 조회
    bool HasSelection() const { return m_hasSelection; }
    bool HasFloating() const { return static_cast<bool>(m_float); }
    // 선택 도구로 고른 객체가 있는지 (픽셀 선택 영역과 동시에 있지 않다)
    bool HasObjectSelection() const { return SelectedObject() != nullptr; }
    bool IsTextEditing() const { return m_textEdit.GetSafeHwnd() != nullptr; }
    bool IsTextEditFocused() const;
    bool GetCursorImagePos(CPoint& pos) const;
    bool GetSelectionSize(CSize& size) const;

    // 진행 중인 텍스트, 떠 있는 선택 영역을 모두 확정한다.
    void CommitPending();
    // Esc 키
    void CancelInteraction();

    void ClearSelection(bool commit);
    void CommitText();
    void CancelText();
    void SelectAll();
    void DeleteSelection();
    // 리본/메뉴에서 바꾼 m_state 값(property)을 선택한 객체에 적용한다. 선택이 없거나 바뀐 게 없으면 아무것도 안 한다.
    void ApplyStateToSelectedObject(StyleProperty property);
    // 객체 병합 / 순서 변경. 실제로 바뀔 때만 기록을 남긴다.
    bool HasObjects() const;
    bool CanBringSelectedObjectToFront() const;
    bool CanSendSelectedObjectToBack() const;
    void MergeAllObjects();
    void MergeSelectedObject();
    void BringSelectedObjectToFront();
    void SendSelectedObjectToBack();
    // 선택한 객체 하나만 자기 가운데를 기준으로 돌리거나 뒤집는다.
    void TransformSelectedObject(FlipRotate op);
    bool CopySelection();
    bool PasteImage(ImageOps::ImagePtr image);
    bool CropToSelection();
    // 선택 영역을 들어 올려(필요하면) 떠 있는 이미지를 돌려준다. 회전, 반전 등에 쓴다.
    CImage* LiftSelection();
    void ReplaceFloating(ImageOps::ImagePtr image);

    void OnToolChanged();
    void OnStateChanged();
    void OnDocumentChanged(bool resetScroll);

    void ZoomIn();
    void ZoomOut();
    void ZoomTo(double zoom);
    void ZoomToFit();

protected:
    afx_msg void OnPaint();
    afx_msg BOOL OnEraseBkgnd(CDC* pDC);
    afx_msg void OnSize(UINT nType, int cx, int cy);
    afx_msg void OnHScroll(UINT nSBCode, UINT nPos, CScrollBar* pScrollBar);
    afx_msg void OnVScroll(UINT nSBCode, UINT nPos, CScrollBar* pScrollBar);
    afx_msg BOOL OnMouseWheel(UINT nFlags, short zDelta, CPoint pt);
    afx_msg void OnMouseHWheel(UINT nFlags, short zDelta, CPoint pt);
    afx_msg void OnLButtonDown(UINT nFlags, CPoint point);
    afx_msg void OnLButtonUp(UINT nFlags, CPoint point);
    afx_msg void OnRButtonDown(UINT nFlags, CPoint point);
    afx_msg void OnRButtonUp(UINT nFlags, CPoint point);
    afx_msg void OnMouseMove(UINT nFlags, CPoint point);
    afx_msg void OnMouseLeave();
    afx_msg BOOL OnSetCursor(CWnd* pWnd, UINT nHitTest, UINT message);
    afx_msg void OnCaptureChanged(CWnd* pWnd);
    afx_msg void OnTimer(UINT_PTR nIDEvent);
    afx_msg void OnKeyDown(UINT nChar, UINT nRepCnt, UINT nFlags);
    afx_msg UINT OnGetDlgCode();
    afx_msg HBRUSH OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor);
    afx_msg void OnTextChanged();
    DECLARE_MESSAGE_MAP()

private:
    enum class Action { None, Freehand, Shape, Selecting, MovingSelection, MovingObject, ResizingObject, ResizeCanvas };
    enum class Handle { None, Right, Bottom, Corner };

    int S(int value) const { return MulDiv(value, m_dpi, 96); }
    double Zoom() const { return m_state->zoom; }
    int Margin() const { return S(16); }
    int ScaledWidth() const;
    int ScaledHeight() const;

    // 좌표 변환
    CPoint Origin() const;
    CPoint ViewToImage(CPoint view) const;
    CPoint ImageToView(CPoint image) const;
    CRect ImageToView(const CRect& image) const;
    CRect CanvasViewRect() const;
    bool InsideImage(CPoint image) const;

    void UpdateScrollBars();
    void ScrollTo(int x, int y);
    void ZoomAt(double zoom, CPoint anchor);
    void ZoomStep(bool zoomIn, CPoint anchor);
    void Notify(WPARAM flags);
    void InvalidateImageRect(const CRect& imageRect);

    // 마우스 동작
    void BeginAction(CPoint point, int button);
    void StartCapture(Action action, int button);
    void FinishAction();
    void CancelAction();

    void BeginFreehand(CPoint image, int button);
    void StrokeSegment(CPoint a, CPoint b);
    // 지금 도구로 그리면 남길 자국 종류. 자국 객체로 만들지 않는 도구(에어브러시, 지우개 등)는 없음
    std::optional<StrokeKind> StrokeKindForTool() const;
    void InvalidateStroke(CPoint a, CPoint b);
    // a → b로 지나가는 지우개(한 변 size)에 닿는 객체를 그림 조각으로 바꾸고 덮인 픽셀을 비운다.
    // 기록은 남기지 않는다(BeginFreehand에서 남겼다). 바뀐 객체는 m_erasedObjects에 모은다.
    void EraseObjectsAlong(CPoint a, CPoint b, int size);
    // 지우개를 뗄 때: m_erasedObjects의 그림 조각을 떨어진 조각마다 객체로 나눈다.
    void SplitErasedObjects();
    void Spray(CPoint center);
    void BeginShape(CPoint image, int button);
    void UpdateShape(CPoint image);
    ShapeObject MakeShape(CPoint p0, CPoint p1) const;
    void InvalidatePreview();
    void FillAt(CPoint image, int button);
    void PickColor(CPoint image, int button);
    void BeginSelect(CPoint image);
    // 객체 선택, 이동
    const PaintObject* SelectedObject() const;
    int HitTolerance() const;
    ObjectId ObjectAt(CPoint image) const;
    // 채우기 도구가 바꿀 객체와 부분. 보이는 부분을 먼저 찾고, 없으면 비어 있는 도형의 안쪽을 찾는다.
    ObjectId FillTargetAt(CPoint image, ObjectPart& part) const;
    // 기록 없이 rect와 겹치는 객체를 비트맵에 굳힌다. (픽셀 선택을 들어 올리거나 지우기 전에)
    void BakeObjectsIn(const CRect& rect);
    void SetSelectedObject(ObjectId id);
    bool IsTextObject(ObjectId id) const;
    // 기록을 남기고 ids를 비트맵에 병합한 뒤 객체 선택을 푼다.
    void MergeObjects(const std::vector<ObjectId>& ids);
    void InvalidateSelectedObject();
    void BeginMoveObject(CPoint image);
    void UpdateMoveObject(CPoint image);
    void NudgeSelectedObject(CSize delta);
    // 선택한 객체의 크기 조절 핸들 (화면 좌표)
    CRect ShapeFrameView(const ShapeObject& shape) const;
    std::vector<std::pair<ResizeHandle, CPoint>> ObjectHandleCenters() const;
    CRect ObjectHandleRect(CPoint center) const;
    ResizeHandle ObjectHandleAt(CPoint view) const;
    LPCTSTR ObjectHandleCursor(ResizeHandle handle) const;
    void BeginResizeObject(ResizeHandle handle, CPoint view);
    void UpdateResizeObject(CPoint image);
    void Lift();
    void BeginText(CPoint image);
    void EditTextObject(ObjectId id);
    void OpenTextEdit();
    void UpdateTextEditFont();
    void UpdateTextRect(const CString& text);
    void CloseTextEdit();
    void PositionTextEdit();
    TextObject& TextDraft() { return std::get<TextObject>(m_textDraft.data); }

    Handle HitHandle(CPoint view) const;
    CRect HandleRect(Handle handle) const;
    CRect EraserViewRect() const;
    void ShowContextMenu(CPoint view);
    void DrawOverlays(CDC& dc);

    PaintDocument* m_doc = nullptr;
    PaintState* m_state = nullptr;
    int m_dpi = 96;
    int m_scrollX = 0;
    int m_scrollY = 0;
    bool m_updatingScroll = false;

    Action m_action = Action::None;
    int m_button = 0;                 // 1 = 왼쪽, 2 = 오른쪽
    COLORREF m_strokeColor = 0;
    std::vector<ObjectId> m_erasedObjects;   // 이번 지우개 드래그로 그림 조각이 된 객체
    CPoint m_last;                    // 자유 그리기 직전 점
    CPoint m_shapeStart, m_shapeEnd;
    // 드래그 중인 도형. 문서에는 없고 화면에만 다른 객체들 위에 그린다. 마우스를 떼면 문서에 추가한다.
    std::optional<PaintObject> m_preview;

    // 선택 영역 (이미지 좌표, 오른쪽/아래 경계 제외)
    bool m_hasSelection = false;
    CRect m_selRect;
    CPoint m_selStart;
    CPoint m_dragOffset;
    CPoint m_moveOrigin;
    ImageOps::ImagePtr m_float;       // 들어 올린 선택 영역

    // 선택한 객체. 번호로 기억하므로 실행 취소로 객체가 사라지면 선택도 보이지 않는다.
    ObjectId m_selectedObject = kNoObject;
    CPoint m_objectDragStart;         // 끌기 시작한 점 (이미지 좌표)
    CSize m_objectMoved;              // 끌기 시작한 뒤 지금까지 옮긴 양
    bool m_objectMovePushed = false;  // 이번 끌기에서 기록을 남겼는지
    unsigned m_nudgeStateId = 0;      // 방향키 이동 직후의 문서 상태 번호 (연속 이동을 한 기록으로 묶음)
    ResizeHandle m_objectHandle = ResizeHandle::None;   // 끌고 있는 크기 조절 핸들
    std::optional<PaintObject> m_resizeOriginal;        // 크기 조절을 시작할 때의 객체
    CSize m_resizeGrabOffset;         // 핸들 기준점 - 누른 점 (누르는 순간 튀지 않게)

    // 캔버스 크기 조절 핸들
    Handle m_handle = Handle::None;
    CSize m_resizeSize;

    // 텍스트 도구
    CEdit m_textEdit;
    CFont m_editFont;
    CRect m_textRect;                 // 이미지 좌표
    // 편집 중인 텍스트의 글꼴, 색, 위치. 새 텍스트면 id = kNoObject, 다시 편집이면 그 객체의 번호
    // (그 객체는 편집하는 동안 합성 이미지에서 빠진다)
    PaintObject m_textDraft{ kNoObject, TextObject{} };

    // 마우스 위치
    bool m_mouseInside = false;
    bool m_trackingLeave = false;
    CPoint m_hoverImage;

    std::mt19937 m_rng{ std::random_device{}() };
};
