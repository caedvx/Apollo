// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "apollo/api/subsonic_api.hpp"

/// The playlist half of core's FakeSubsonicApi, locked because TasteService calls it from its executor thread.
class FakeSubsonicApi : public apollo::SubsonicApi {
public:
    std::vector<std::string> calls() {
        std::scoped_lock lock{mutex_};
        return calls_;
    }
    std::map<std::string, apollo::PlaylistWithSongs> playlists() {
        std::scoped_lock lock{mutex_};
        return playlists_;
    }
    void setFailing(bool failing) {
        std::scoped_lock lock{mutex_};
        failing_ = failing;
    }

    void ping() override { call("ping"); }
    std::vector<apollo::Artist> getArtists() override { return unused<std::vector<apollo::Artist>>(); }
    apollo::ArtistWithAlbums getArtist(const std::string&) override { return unused<apollo::ArtistWithAlbums>(); }
    std::vector<apollo::Album> getAlbumList2(const std::string&, int, int) override {
        return unused<std::vector<apollo::Album>>();
    }
    apollo::AlbumWithSongs getAlbum(const std::string&) override { return unused<apollo::AlbumWithSongs>(); }
    apollo::Song getSong(const std::string&) override { return unused<apollo::Song>(); }
    apollo::SearchResult search3(const std::string&, int, int, int) override { return unused<apollo::SearchResult>(); }
    std::vector<apollo::Song> getSimilarSongs(const std::string&, int) override {
        return unused<std::vector<apollo::Song>>();
    }
    std::vector<apollo::Song> getSimilarSongs2(const std::string&, int) override {
        return unused<std::vector<apollo::Song>>();
    }
    std::vector<apollo::Song> getRandomSongs(int) override { return unused<std::vector<apollo::Song>>(); }
    void scrobble(const std::string&, bool, std::optional<std::int64_t>) override { unused<int>(); }

    std::vector<apollo::Playlist> getPlaylists() override {
        std::scoped_lock lock{mutex_};
        call("getPlaylists");
        std::vector<apollo::Playlist> out;
        for (const auto& [id, pl] : playlists_) out.push_back(pl.playlist);
        return out;
    }
    apollo::PlaylistWithSongs getPlaylist(const std::string& id) override {
        std::scoped_lock lock{mutex_};
        call("getPlaylist:" + id);
        return find(id);
    }
    void createPlaylist(const std::string& name, const std::vector<std::string>& songIds) override {
        std::scoped_lock lock{mutex_};
        call("createPlaylist:" + name);
        apollo::PlaylistWithSongs pl;
        pl.playlist.id = "pl" + std::to_string(playlists_.size());
        pl.playlist.name = name;
        setSongs(pl, songIds);
        playlists_[pl.playlist.id] = pl;
    }
    void replacePlaylistSongs(const std::string& id, const std::vector<std::string>& songIds) override {
        std::scoped_lock lock{mutex_};
        call("replacePlaylistSongs:" + id);
        auto pl = find(id);
        setSongs(pl, songIds);
        playlists_[id] = pl;
    }
    void updatePlaylist(const std::string& id, const apollo::UpdatePlaylist& update) override {
        std::scoped_lock lock{mutex_};
        call("updatePlaylist:" + id);
        auto pl = find(id);
        if (update.comment) pl.playlist.comment = update.comment;
        playlists_[id] = pl;
    }
    std::string streamUrl(const std::string& id) override { return "stream/" + id; }
    std::string coverArtUrl(const std::string& id, std::optional<int>) override { return "cover/" + id; }

private:
    void call(std::string name) {
        calls_.push_back(std::move(name));
        if (failing_) throw apollo::ApiError{"offline"};
    }

    template <typename T>
    static T unused() {
        throw apollo::ApiError{"unused"};
    }

    apollo::PlaylistWithSongs find(const std::string& id) {
        auto it = playlists_.find(id);
        if (it == playlists_.end()) throw apollo::ApiError{"not found: " + id};
        return it->second;
    }

    static void setSongs(apollo::PlaylistWithSongs& pl, const std::vector<std::string>& ids) {
        pl.songs.clear();
        for (const auto& id : ids) {
            apollo::Song s;
            s.id = id;
            pl.songs.push_back(s);
        }
        pl.playlist.songCount = static_cast<int>(ids.size());
    }

    std::mutex mutex_;
    std::vector<std::string> calls_;
    std::map<std::string, apollo::PlaylistWithSongs> playlists_;
    bool failing_ = false;
};
