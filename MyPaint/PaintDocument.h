#pragma once
#include "ImageOps.h"
#include "PaintObject.h"

// 도화지 이미지, 그 위의 객체 목록, 파일 경로, 실행 취소/다시 실행 기록을 관리한다.
class PaintDocument
{
public:
    PaintDocument();

    bool NewImage(int width, int height);
    bool Open(const CString& path, CString& error);
    bool Save(const CString& path);

    // 비트맵. 고칠 수 있는 접근이므로 부르면 비트맵이 바뀐 것으로 보고 합성 이미지를 다시 만든다.
    // 읽기만 할 때(화면, 저장, 복사, 스포이트)는 Composite()를 쓴다.
    CImage& Image() { m_compositeDirty = true; return *m_image; }
    // 비트맵 위에 객체를 그린 이미지. 객체가 없으면 비트맵 자체를 돌려준다.
    // 비트맵이나 객체가 바뀐 뒤 처음 부를 때만 다시 만든다. 돌려받은 이미지는 고치지 않는다.
    CImage& Composite();
    int Width() const { return m_image->GetWidth(); }
    int Height() const { return m_image->GetHeight(); }

    // 이미지를 통째로 바꾼다. 호출 전에 PushUndo()를 해 두어야 한다.
    bool ReplaceImage(ImageOps::ImagePtr image);

    // 비트맵 위에 놓인 객체. 앞쪽이 아래, 뒤쪽이 위에 그려진다.
    const std::vector<PaintObject>& Objects() const { return m_objects; }
    // 새 번호를 붙여 맨 위에 추가하고 그 번호를 돌려준다. 호출 전에 PushUndo()를 해 두어야 한다.
    ObjectId AddObject(ObjectData data);
    // 새 번호를 붙여 after 객체 바로 위에 순서대로 넣고 번호들을 돌려준다(after가 없으면 맨 위).
    // 넣으면 다른 객체를 가리키던 포인터는 무효가 된다. 호출 전에 PushUndo()를 해 두어야 한다.
    std::vector<ObjectId> InsertObjectsAfter(ObjectId after, std::vector<ObjectData> data);
    // 번호로 객체를 찾는다. 없으면 nullptr. 고치기 전에 PushUndo()를 해 두어야 한다.
    PaintObject* FindObject(ObjectId id);
    const PaintObject* FindObject(ObjectId id) const;
    // point(이미지 좌표)를 가리키는 맨 위 객체의 번호. 없으면 kNoObject
    ObjectId HitTestObject(CPoint point, int tolerance) const;
    // 객체를 목록에서 뺀다. 호출 전에 PushUndo()를 해 두어야 한다.
    bool RemoveObject(ObjectId id);
    // 합성 이미지에서 잠시 빼 둘 객체(텍스트를 다시 편집하는 동안 편집 창과 겹쳐 보이지 않게). kNoObject면 모두 그린다.
    void SetHiddenObject(ObjectId id);

    // ids의 객체를 목록 순서(아래 → 위)대로 비트맵에 그려 넣고 목록에서 뺀다. 없는 번호는 건너뛴다.
    // 기록은 남기지 않으므로 호출 전에 PushUndo()를 해 두어야 한다. 그려 넣은 개수를 돌려준다.
    size_t MergeObjects(const std::vector<ObjectId>& ids);
    std::vector<ObjectId> ObjectIds() const;   // 아래 → 위 순서
    // 경계가 rect(이미지 좌표)와 겹치는 객체들. 아래 → 위 순서
    std::vector<ObjectId> ObjectsIntersecting(const CRect& rect) const;
    // 그리는 순서(0 = 맨 아래). 없으면 -1
    int ObjectOrder(ObjectId id) const;
    // 크기가 frame이던 이미지 전체를 op대로 돌리거나 뒤집었을 때 모든 객체를 따라 옮긴다.
    // 비트맵은 건드리지 않는다. 호출 전에 PushUndo()를 해 두어야 한다.
    void TransformObjects(FlipRotate op, CSize frame);
    // 맨 위 / 맨 아래로 옮긴다. 옮겼으면 true. 호출 전에 PushUndo()를 해 두어야 한다.
    bool MoveObjectToFront(ObjectId id);
    bool MoveObjectToBack(ObjectId id);

    // 수정 직전에 호출해 현재 상태(픽셀 + 객체 목록)를 기록한다.
    void PushUndo();
    // 마지막 기록으로 되돌리고 그 기록을 버린다(아무것도 바뀌지 않은 작업 취소용).
    void DiscardLastUndo();
    // 마지막 기록의 픽셀을 다시 복사한다(도형 드래그 미리보기용). 객체 목록은 건드리지 않는다.
    void RestoreFromLastUndo();

    bool Undo();
    bool Redo();
    bool CanUndo() const { return !m_undo.empty(); }
    bool CanRedo() const { return !m_redo.empty(); }

    bool IsModified() const { return m_stateId != m_savedId; }
    // 현재 상태 번호. 기록을 남기거나 되돌릴 때마다 바뀐다(연속 동작을 한 기록으로 묶을 때 비교용).
    unsigned StateId() const { return m_stateId; }
    const CString& Path() const { return m_path; }
    CString DisplayName() const;

private:
    // 기록 하나 = 한 시점의 픽셀과 객체 목록.
    // 객체만 바뀐 작업이 이어지면 픽셀은 같으므로 이웃 기록과 사본을 함께 쓴다.
    struct Entry
    {
        std::shared_ptr<const ImageOps::Snapshot> pixels;
        std::vector<PaintObject> objects;
        unsigned stateId = 0;
    };

    // 현재 상태를 기록으로 만든다. neighbor의 픽셀과 같으면 그 사본을 함께 쓴다.
    Entry CaptureState(const Entry* neighbor) const;
    void RebuildComposite();
    void RestoreState(Entry&& entry);
    void ResetHistory();
    void TrimHistory();

    ImageOps::ImagePtr m_image;
    // 비트맵 + 객체를 합친 결과. 객체가 있을 때만 만든다. 크기가 같으면 버퍼를 다시 쓴다.
    ImageOps::ImagePtr m_composite;
    bool m_compositeDirty = true;
    ObjectId m_hiddenObject = kNoObject;
    std::vector<PaintObject> m_objects;
    // 객체 번호는 기록과 상관없이 계속 늘어난다. 되돌린 뒤 새로 만든 객체도 옛 번호와 겹치지 않는다.
    ObjectId m_nextObjectId = 1;
    std::deque<Entry> m_undo;
    std::vector<Entry> m_redo;
    // 상태마다 고유 번호를 붙여 저장 시점과 비교해 수정 여부를 판단한다.
    unsigned m_stateId = 0;
    unsigned m_savedId = 0;
    unsigned m_nextId = 1;
    CString m_path;
};
