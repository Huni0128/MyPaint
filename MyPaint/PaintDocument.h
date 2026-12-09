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

    CImage& Image() { return *m_image; }
    int Width() const { return m_image->GetWidth(); }
    int Height() const { return m_image->GetHeight(); }

    // 이미지를 통째로 바꾼다. 호출 전에 PushUndo()를 해 두어야 한다.
    bool ReplaceImage(ImageOps::ImagePtr image);

    // 비트맵 위에 놓인 객체. 앞쪽이 아래, 뒤쪽이 위에 그려진다.
    const std::vector<PaintObject>& Objects() const { return m_objects; }
    // 새 번호를 붙여 맨 위에 추가하고 그 번호를 돌려준다. 호출 전에 PushUndo()를 해 두어야 한다.
    ObjectId AddObject(ObjectData data);
    // 번호로 객체를 찾는다. 없으면 nullptr. 고치기 전에 PushUndo()를 해 두어야 한다.
    PaintObject* FindObject(ObjectId id);
    const PaintObject* FindObject(ObjectId id) const;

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
    void RestoreState(Entry&& entry);
    void ResetHistory();
    void TrimHistory();

    ImageOps::ImagePtr m_image;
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
