// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <functional>
#include <mutex>
#include <string>
#include <unordered_set>
#include <vector>

#include "apollo/model/models.hpp"
#include "apollo/taste/taste_sync.hpp"

namespace apollo {

/// What mixes know about the listener: reranks candidates and learns from songs that mixes picked.
class Taste {
public:
    virtual ~Taste() = default;
    virtual std::vector<Song> rank(const std::vector<Song>& candidates, int count) = 0;
    virtual std::unordered_set<std::string> boosted(const std::vector<Song>&) { return {}; }
    virtual void picked(const std::vector<std::string>& ids) = 0;
    virtual void handQueued(const std::vector<std::string>& ids) = 0;
    virtual bool isPicked(const std::string& id) = 0;
    virtual void skipped(const Song& song) = 0;
    virtual void playedThrough(const Song& song) = 0;
};

class NoTaste : public Taste {
public:
    std::vector<Song> rank(const std::vector<Song>& candidates, int) override { return candidates; }
    void picked(const std::vector<std::string>&) override {}
    void handQueued(const std::vector<std::string>&) override {}
    bool isPicked(const std::string&) override { return false; }
    void skipped(const Song&) override {}
    void playedThrough(const Song&) override {}
};

Taste& noTaste();

class LearningTaste : public Taste {
public:
    using Post = std::function<void(std::function<void()>)>;

    /// skipped() and playedThrough() hand their sync.record call to post, so the caller's thread never blocks.
    LearningTaste(TasteSync& sync, Post post, Clock clock = currentTimeMs);

    std::vector<Song> rank(const std::vector<Song>& candidates, int count) override;
    std::unordered_set<std::string> boosted(const std::vector<Song>& candidates) override;
    void picked(const std::vector<std::string>& ids) override;
    void handQueued(const std::vector<std::string>& ids) override;
    bool isPicked(const std::string& id) override;
    void skipped(const Song& song) override;
    void playedThrough(const Song& song) override;

private:
    TasteSync& sync_;
    Post post_;
    Clock clock_;
    std::mutex picksMutex_;
    std::unordered_set<std::string> picks_;
};

}  // namespace apollo
