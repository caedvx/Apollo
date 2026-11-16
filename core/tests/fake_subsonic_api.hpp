// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "apollo/api/subsonic_api.hpp"

class FakeSubsonicApi : public apollo::SubsonicApi {
public:
    std::map<std::string, apollo::Song> songs;
    std::map<std::string, apollo::AlbumWithSongs> albums;
    std::map<std::string, std::vector<apollo::Song>> similar;
    std::map<std::string, std::vector<apollo::Song>> similar2;
    std::vector<apollo::Song> random;
    std::map<std::string, apollo::PlaylistWithSongs> playlists;
    std::map<std::string, apollo::Lyrics> lyrics;
    bool failing = false;
    std::vector<std::string> calls;
    std::function<void()> onSimilarSongs;

    void ping() override { call("ping"); }
    std::vector<apollo::Artist> getArtists() override { call("getArtists"); return {}; }
    apollo::ArtistWithAlbums getArtist(const std::string&) override {
        call("getArtist");
        throw apollo::ApiError{"unused"};
    }
    std::vector<apollo::Album> getAlbumList2(const std::string&, int, int) override {
        call("getAlbumList2");
        return {};
    }
    apollo::AlbumWithSongs getAlbum(const std::string& id) override {
        call("getAlbum:" + id);
        return find(albums, id);
    }
    apollo::Song getSong(const std::string& id) override {
        call("getSong:" + id);
        return find(songs, id);
    }
    apollo::SearchResult search3(const std::string&, int, int, int) override {
        call("search3");
        return {};
    }
    std::vector<apollo::Song> getSimilarSongs(const std::string& id, int count) override {
        if (onSimilarSongs) onSimilarSongs();
        call("getSimilarSongs:" + id + ":" + std::to_string(count));
        return take(similar, id, count);
    }
    std::vector<apollo::Song> getSimilarSongs2(const std::string& artistId, int count) override {
        call("getSimilarSongs2:" + artistId + ":" + std::to_string(count));
        return take(similar2, artistId, count);
    }
    std::vector<apollo::Song> getRandomSongs(int size) override {
        call("getRandomSongs:" + std::to_string(size));
        return {random.begin(), random.begin() + std::min<std::size_t>(random.size(), std::max(size, 0))};
    }
    void scrobble(const std::string& id, bool submission, std::optional<std::int64_t>) override {
        call("scrobble:" + id + ":" + (submission ? "true" : "false"));
    }
    std::vector<apollo::Playlist> getPlaylists() override {
        call("getPlaylists");
        std::vector<apollo::Playlist> out;
        for (const auto& [id, pl] : playlists) out.push_back(pl.playlist);
        return out;
    }
    apollo::PlaylistWithSongs getPlaylist(const std::string& id) override {
        call("getPlaylist:" + id);
        return find(playlists, id);
    }
    void createPlaylist(const std::string& name, const std::vector<std::string>& songIds) override {
        call("createPlaylist:" + name);
        apollo::PlaylistWithSongs pl;
        pl.playlist.id = "pl" + std::to_string(playlists.size());
        pl.playlist.name = name;
        setSongs(pl, songIds);
        playlists[pl.playlist.id] = pl;
    }
    void replacePlaylistSongs(const std::string& id, const std::vector<std::string>& songIds) override {
        call("replacePlaylistSongs:" + id);
        auto it = playlists.find(id);
        if (it == playlists.end()) throw apollo::ApiError{"not found: " + id};
        setSongs(it->second, songIds);
    }
    void updatePlaylist(const std::string& id, const apollo::UpdatePlaylist& update) override {
        call("updatePlaylist:" + id);
        auto it = playlists.find(id);
        if (it == playlists.end()) throw apollo::ApiError{"not found: " + id};
        if (update.comment) it->second.playlist.comment = update.comment;
    }
    std::optional<apollo::Lyrics> getLyrics(const std::string& id) override {
        call("getLyrics:" + id);
        auto it = lyrics.find(id);
        if (it == lyrics.end()) return std::nullopt;
        return it->second;
    }
    std::string streamUrl(const std::string& id) override { return "stream/" + id; }
    std::string coverArtUrl(const std::string& id, std::optional<int>) override { return "cover/" + id; }

private:
    void call(std::string name) {
        calls.push_back(std::move(name));
        if (failing) throw apollo::ApiError{"offline"};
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

    template <typename V>
    static V find(const std::map<std::string, V>& m, const std::string& id) {
        auto it = m.find(id);
        if (it == m.end()) throw apollo::ApiError{"not found: " + id};
        return it->second;
    }

    static std::vector<apollo::Song> take(const std::map<std::string, std::vector<apollo::Song>>& m,
                                          const std::string& key, int count) {
        auto it = m.find(key);
        if (it == m.end()) return {};
        const auto n = std::min<std::size_t>(it->second.size(), std::max(count, 0));
        return {it->second.begin(), it->second.begin() + n};
    }
};
