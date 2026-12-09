#include "pch.h"
#include "PaintDocument.h"

namespace
{
constexpr size_t kMaxUndoCount = 50;
constexpr size_t kMaxUndoBytes = static_cast<size_t>(512) * 1024 * 1024;
}

PaintDocument::PaintDocument()
{
    NewImage(960, 600);
}

bool PaintDocument::NewImage(int width, int height)
{
    ImageOps::ImagePtr image = ImageOps::CreateCanvas(width, height, ImageOps::kWhite);
    if (!image)
        return false;

    m_image = std::move(image);
    m_objects.clear();
    m_compositeDirty = true;
    m_path.Empty();
    ResetHistory();
    return true;
}

bool PaintDocument::Open(const CString& path, CString& error)
{
    ImageOps::ImagePtr image = ImageOps::LoadFromFile(path, error);
    if (!image)
        return false;

    m_image = std::move(image);
    m_objects.clear();
    m_compositeDirty = true;
    m_path = path;
    ResetHistory();
    return true;
}

bool PaintDocument::Save(const CString& path)
{
    if (!ImageOps::SaveToFile(Composite(), path))
        return false;

    m_path = path;
    m_savedId = m_stateId;
    return true;
}

bool PaintDocument::ReplaceImage(ImageOps::ImagePtr image)
{
    if (!image)
        return false;
    m_image = std::move(image);
    m_compositeDirty = true;
    return true;
}

ObjectId PaintDocument::AddObject(ObjectData data)
{
    const ObjectId id = m_nextObjectId++;
    m_compositeDirty = true;
    m_objects.push_back(PaintObject{ id, std::move(data) });
    return id;
}

PaintObject* PaintDocument::FindObject(ObjectId id)
{
    // 고칠 수 있는 접근이므로 객체가 바뀐 것으로 본다.
    PaintObject* object = const_cast<PaintObject*>(std::as_const(*this).FindObject(id));
    if (object)
        m_compositeDirty = true;
    return object;
}

const PaintObject* PaintDocument::FindObject(ObjectId id) const
{
    for (const PaintObject& object : m_objects)
    {
        if (object.id == id)
            return &object;
    }
    return nullptr;
}

ObjectId PaintDocument::HitTestObject(CPoint point, int tolerance) const
{
    // 뒤쪽이 위에 그려지므로 뒤에서부터 찾는다.
    for (auto it = m_objects.rbegin(); it != m_objects.rend(); ++it)
    {
        if (PaintObjects::HitTest(*it, point, tolerance))
            return it->id;
    }
    return kNoObject;
}

bool PaintDocument::RemoveObject(ObjectId id)
{
    const auto it = std::find_if(m_objects.begin(), m_objects.end(),
        [id](const PaintObject& object) { return object.id == id; });
    if (it == m_objects.end())
        return false;
    m_objects.erase(it);
    m_compositeDirty = true;
    return true;
}

void PaintDocument::SetHiddenObject(ObjectId id)
{
    if (id == m_hiddenObject)
        return;
    m_hiddenObject = id;
    m_compositeDirty = true;
}

CImage& PaintDocument::Composite()
{
    if (m_objects.empty())
    {
        m_composite.reset();   // 큰 이미지에서 쓸모없는 버퍼를 들고 있지 않는다.
        return *m_image;
    }
    if (m_compositeDirty || !m_composite)
        RebuildComposite();
    return *m_composite;
}

void PaintDocument::RebuildComposite()
{
    const bool sameSize = m_composite &&
        m_composite->GetWidth() == m_image->GetWidth() &&
        m_composite->GetHeight() == m_image->GetHeight();
    if (sameSize)
        ImageOps::Blit(*m_composite, *m_image, 0, 0);
    else
        m_composite = ImageOps::Clone(*m_image);

    {
        CImageDC hdc(*m_composite);
        CDC* dc = CDC::FromHandle(hdc);
        for (const PaintObject& object : m_objects)
        {
            if (object.id != m_hiddenObject)
                PaintObjects::Render(*dc, object);
        }
    }
    m_compositeDirty = false;
}

PaintDocument::Entry PaintDocument::CaptureState(const Entry* neighbor) const
{
    Entry entry;
    if (neighbor && neighbor->pixels && ImageOps::Matches(*neighbor->pixels, *m_image))
        entry.pixels = neighbor->pixels;
    else
        entry.pixels = std::make_shared<const ImageOps::Snapshot>(ImageOps::Capture(*m_image));
    entry.objects = m_objects;
    entry.stateId = m_stateId;
    return entry;
}

void PaintDocument::RestoreState(Entry&& entry)
{
    m_compositeDirty = true;
    ImageOps::Restore(*entry.pixels, m_image);
    m_objects = std::move(entry.objects);
    m_stateId = entry.stateId;
}

void PaintDocument::PushUndo()
{
    m_undo.push_back(CaptureState(m_undo.empty() ? nullptr : &m_undo.back()));
    m_redo.clear();
    m_stateId = m_nextId++;
    TrimHistory();
}

void PaintDocument::DiscardLastUndo()
{
    if (m_undo.empty())
        return;

    Entry entry = std::move(m_undo.back());
    m_undo.pop_back();
    RestoreState(std::move(entry));
}

void PaintDocument::RestoreFromLastUndo()
{
    if (!m_undo.empty())
    {
        ImageOps::Restore(*m_undo.back().pixels, m_image);
        m_compositeDirty = true;
    }
}

bool PaintDocument::Undo()
{
    if (m_undo.empty())
        return false;

    // 되돌릴 기록과 현재 픽셀이 같으면(객체만 바뀐 작업) 사본을 함께 쓴다.
    m_redo.push_back(CaptureState(&m_undo.back()));
    Entry entry = std::move(m_undo.back());
    m_undo.pop_back();
    RestoreState(std::move(entry));
    return true;
}

bool PaintDocument::Redo()
{
    if (m_redo.empty())
        return false;

    m_undo.push_back(CaptureState(&m_redo.back()));
    Entry entry = std::move(m_redo.back());
    m_redo.pop_back();
    RestoreState(std::move(entry));
    return true;
}

CString PaintDocument::DisplayName() const
{
    if (m_path.IsEmpty())
        return _T("제목 없음");
    return PathFindFileName(m_path);
}

void PaintDocument::ResetHistory()
{
    m_undo.clear();
    m_redo.clear();
    m_stateId = m_savedId = m_nextId++;
}

void PaintDocument::TrimHistory()
{
    // 픽셀 사본은 이웃 기록끼리만 함께 쓰므로, 앞 기록과 다른 사본만 센다.
    auto totalBytes = [this]()
    {
        size_t total = 0;
        const ImageOps::Snapshot* previous = nullptr;
        for (const Entry& entry : m_undo)
        {
            if (entry.pixels.get() != previous)
                total += entry.pixels->Bytes();
            previous = entry.pixels.get();
        }
        return total;
    };

    // 개수 제한과 메모리 제한을 넘으면 가장 오래된 기록부터 버린다.
    while (m_undo.size() > kMaxUndoCount || (m_undo.size() > 1 && totalBytes() > kMaxUndoBytes))
        m_undo.pop_front();
}

// ---------------------------------------------------------------------------
// 객체 병합, 순서

size_t PaintDocument::MergeObjects(const std::vector<ObjectId>& ids)
{
    const auto picked = [&ids](const PaintObject& object)
    {
        return std::find(ids.begin(), ids.end(), object.id) != ids.end();
    };

    size_t merged = 0;
    {
        // 목록 순서대로 그려야 겹친 모양이 화면과 같다.
        CImageDC hdc(*m_image);
        CDC* dc = CDC::FromHandle(hdc);
        for (const PaintObject& object : m_objects)
        {
            if (picked(object))
            {
                PaintObjects::Render(*dc, object);
                ++merged;
            }
        }
    }
    m_objects.erase(std::remove_if(m_objects.begin(), m_objects.end(), picked), m_objects.end());
    m_compositeDirty = true;
    return merged;
}

std::vector<ObjectId> PaintDocument::ObjectIds() const
{
    std::vector<ObjectId> ids;
    ids.reserve(m_objects.size());
    for (const PaintObject& object : m_objects)
        ids.push_back(object.id);
    return ids;
}

int PaintDocument::ObjectOrder(ObjectId id) const
{
    for (size_t i = 0; i < m_objects.size(); ++i)
    {
        if (m_objects[i].id == id)
            return static_cast<int>(i);
    }
    return -1;
}

bool PaintDocument::MoveObjectToFront(ObjectId id)
{
    const int order = ObjectOrder(id);
    if (order < 0 || order == static_cast<int>(m_objects.size()) - 1)
        return false;
    // [order]를 맨 끝으로 보내고 나머지는 순서를 유지한다.
    std::rotate(m_objects.begin() + order, m_objects.begin() + order + 1, m_objects.end());
    m_compositeDirty = true;
    return true;
}

bool PaintDocument::MoveObjectToBack(ObjectId id)
{
    const int order = ObjectOrder(id);
    if (order <= 0)
        return false;
    // [order]를 맨 앞으로 보내고 나머지는 순서를 유지한다.
    std::rotate(m_objects.begin(), m_objects.begin() + order, m_objects.begin() + order + 1);
    m_compositeDirty = true;
    return true;
}

std::vector<ObjectId> PaintDocument::ObjectsIntersecting(const CRect& rect) const
{
    std::vector<ObjectId> ids;
    for (const PaintObject& object : m_objects)
    {
        CRect overlap;
        if (overlap.IntersectRect(PaintObjects::Bounds(object), rect))
            ids.push_back(object.id);
    }
    return ids;
}

void PaintDocument::TransformObjects(FlipRotate op, CSize frame)
{
    for (PaintObject& object : m_objects)
        PaintObjects::Transform(object, op, frame);
    m_compositeDirty = true;
}

std::vector<ObjectId> PaintDocument::InsertObjectsAfter(ObjectId after, std::vector<ObjectData> data)
{
    std::vector<PaintObject> added;
    std::vector<ObjectId> ids;
    for (ObjectData& item : data)
    {
        ids.push_back(m_nextObjectId);
        added.push_back(PaintObject{ m_nextObjectId++, std::move(item) });
    }

    auto at = std::find_if(m_objects.begin(), m_objects.end(), [&](const PaintObject& o) { return o.id == after; });
    if (at != m_objects.end())
        ++at;
    m_objects.insert(at, std::make_move_iterator(added.begin()), std::make_move_iterator(added.end()));
    m_compositeDirty = true;
    return ids;
}
