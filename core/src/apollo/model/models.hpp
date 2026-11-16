// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <optional>
#include <string>
#include <vector>

namespace apollo {

struct Song {
    std::string id;
    std::string title;
    std::optional<std::string> artist;
    std::optional<std::string> artistId;
    std::optional<std::string> album;
    std::optional<std::string> albumId;
    std::optional<std::string> coverArt;
    std::optional<int> durationSec;
    std::optional<int> track;
    std::optional<int> discNumber;
    std::optional<std::string> suffix;
    std::optional<int> bitRate;
    std::optional<int> samplingRate;
    std::optional<int> bitDepth;
    bool starred = false;
    std::optional<int> userRating;
    std::optional<std::string> genre;
    std::optional<int> year;
    std::optional<int> playCount;
    /** MusicBrainz recording id, when the file is tagged with one. */
    std::optional<std::string> musicBrainzId;
    bool operator==(const Song&) const = default;
};

struct Album {
    std::string id;
    std::string name;
    std::optional<std::string> artist;
    std::optional<std::string> artistId;
    std::optional<std::string> coverArt;
    std::optional<int> year;
    std::optional<int> songCount;
    bool starred = false;
    std::optional<int> userRating;
    std::optional<std::string> genre;
    std::optional<int> playCount;
    std::optional<std::string> musicBrainzId;
    bool operator==(const Album&) const = default;
};

struct Artist {
    std::string id;
    std::string name;
    std::optional<std::string> coverArt;
    std::optional<int> albumCount;
    bool starred = false;
    std::optional<std::string> musicBrainzId;
    bool operator==(const Artist&) const = default;
};

struct AlbumWithSongs {
    Album album;
    std::vector<Song> songs;
    bool operator==(const AlbumWithSongs&) const = default;
};

struct ArtistWithAlbums {
    Artist artist;
    std::vector<Album> albums;
    bool operator==(const ArtistWithAlbums&) const = default;
};

struct SearchResult {
    std::vector<Artist> artists;
    std::vector<Album> albums;
    std::vector<Song> songs;
    bool operator==(const SearchResult&) const = default;
};

enum class SeedType { Artist, Album, Track };

struct Playlist {
    std::string id;
    std::string name;
    int songCount = 0;
    int durationSec = 0;
    std::optional<std::string> coverArt;
    std::optional<std::string> owner;
    std::optional<std::string> comment;
    bool operator==(const Playlist&) const = default;
};

struct PlaylistWithSongs {
    Playlist playlist;
    std::vector<Song> songs;
    bool operator==(const PlaylistWithSongs&) const = default;
};

struct Starred {
    std::vector<Artist> artists;
    std::vector<Album> albums;
    std::vector<Song> songs;
    bool operator==(const Starred&) const = default;
};

struct Genre {
    std::string name;
    int songCount = 0;
    int albumCount = 0;
    bool operator==(const Genre&) const = default;
};

}  // namespace apollo
