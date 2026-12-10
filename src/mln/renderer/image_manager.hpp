#pragma once

#include <mln/style/image_impl.hpp>
#include <mln/util/immutable.hpp>

#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace mln {

template <class T>
class Actor;

namespace gfx {
class UploadPass;
} // namespace gfx

class ImageManagerObserver;
class ImageRequestor;

/**
 * @brief tracks requests for icon images from tile workers and sends responses
 * when the requests are fulfilled.
 */
class ImageManager : public std::enable_shared_from_this<ImageManager> {
public:
    static std::shared_ptr<ImageManager> create() { return std::shared_ptr<ImageManager>(new ImageManager()); }
    ImageManager(const ImageManager&) = delete;
    ImageManager& operator=(const ImageManager&) = delete;
    ~ImageManager();

    void setObserver(ImageManagerObserver*);

    void setLoaded(bool);
    bool isLoaded() const;

    void dumpDebugLogs() const;

    const style::Image::Impl* getImage(const std::string&) const;
    const Immutable<style::Image::Impl>* getSharedImage(const std::string&) const;

    void addImage(Immutable<style::Image::Impl>);
    bool updateImage(Immutable<style::Image::Impl>);
    void removeImage(const std::string&);
    // Appends source IDs of tiles currently requesting `id`. Returns true if any requestor has no source ID.
    bool collectSourcesRequesting(const std::string& id, std::unordered_set<std::string>& outSources) const;

    void getImages(ImageRequestor&, ImageRequestPair&&);
    void removeRequestor(ImageRequestor&);
    void notifyIfMissingImageAdded();
    void reduceMemoryUse();
    void reduceMemoryUseIfCacheSizeExceedsLimit();
    Immutable<std::set<std::string>> getAvailableImages() const;

    ImageVersionMap updatedImageVersions;
    std::uint64_t getImageUpdateRevision() const noexcept { return imageUpdateRevision; }
    // Ring of recent (revision, imageId) updates for O(delta) tile atlas syncing.
    const std::vector<std::pair<std::uint64_t, std::string>>& getRecentImageUpdates() const noexcept {
        return recentImageUpdates;
    }
    std::uint64_t getOldestRecentImageRevision() const noexcept { return oldestRecentImageRevision; }

    void clear();

private:
    ImageManager();

    void checkMissingAndNotify(ImageRequestor&, const ImageRequestPair&);
    void notify(ImageRequestor&, const ImageRequestPair&) const;

    bool loaded = false;
    std::uint64_t imageUpdateRevision = 0;
    std::uint64_t oldestRecentImageRevision = 0;
    std::vector<std::pair<std::uint64_t, std::string>> recentImageUpdates;

    std::map<ImageRequestor*, ImageRequestPair> requestors;
    std::map<ImageRequestor*, ImageRequestPair> missingImageRequestors;
    std::map<std::string, std::set<ImageRequestor*>> requestedImages;
    // Tracks every image currently referenced by live tiles (pre-added and on-demand) for per-source relayout.
    std::unordered_map<std::string, std::unordered_set<ImageRequestor*>> activeImageRequestors;
    std::unordered_map<ImageRequestor*, std::vector<std::string>> requestorActiveImages;
    std::size_t requestedImagesCacheSize = 0ul;
    ImageMap images;
    // Mirror of 'ImageMap images;' keys.
    Immutable<std::set<std::string>> availableImages = makeMutable<std::set<std::string>>();

    ImageManagerObserver* observer = nullptr;

    mutable std::recursive_mutex rwLock;
};

class ImageRequestor {
public:
    explicit ImageRequestor(std::shared_ptr<ImageManager>);
    virtual ~ImageRequestor();
    virtual void onImagesAvailable(ImageMap icons,
                                   ImageMap patterns,
                                   ImageVersionMap versionMap,
                                   uint64_t imageCorrelationID) = 0;
    virtual const std::string* requestorSourceID() const { return nullptr; }

    void addPendingRequest(const std::string& imageId) { pendingRequests.insert(imageId); }
    bool hasPendingRequest(const std::string& imageId) const { return pendingRequests.contains(imageId); }
    bool hasPendingRequests() const { return !pendingRequests.empty(); }
    void removePendingRequest(const std::string& imageId) { pendingRequests.erase(imageId); }

private:
    std::shared_ptr<ImageManager> imageManager;

    // Pending requests are image requests that are waiting to be dispatched to the client.
    std::set<std::string> pendingRequests;
};

} // namespace mln
