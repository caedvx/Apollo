// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/shell/page_registry.hpp"

#include "apollo/ui/eq/eq_page.hpp"
#include "apollo/ui/pages/artist_page.hpp"
#include "apollo/ui/pages/artists_page.hpp"
#include "apollo/ui/pages/favourites_page.hpp"
#include "apollo/ui/pages/playlist_page.hpp"
#include "apollo/ui/pages/playlists_page.hpp"
#include "apollo/ui/pages/search_page.hpp"
#include "apollo/ui/pages/songs_page.hpp"
#include "apollo/ui/pages/album_page.hpp"
#include "apollo/ui/pages/home_page.hpp"
#include "apollo/ui/settings/settings_page.hpp"
#include "apollo/ui/shell/page_env.hpp"

namespace apollo::ui {

PageFactory makePages(PageEnv& env) {
    return [&env, placeholder = placeholderPages()](const Dest& dest, QQuickItem* parent) -> Page* {
        // Add a page with one line: include its header above and return it here, e.g.
        //     case Dest::Kind::Home: return new HomePage(env, parent);
        // Album, Artist and Playlist pages read the id from dest.id.
        switch (dest.kind) {
            case Dest::Kind::Artists: return new ArtistsPage(env, parent);
            case Dest::Kind::Artist: return new ArtistPage(env, dest.id, parent);
            case Dest::Kind::Playlists: return new PlaylistsPage(env, parent);
            case Dest::Kind::Playlist: return new PlaylistPage(env, dest.id, parent);
            case Dest::Kind::Favourites: return new FavouritesPage(env, parent);
            case Dest::Kind::Songs: return new SongsPage(env, parent);
            case Dest::Kind::Search: return new SearchPage(env, parent);
            case Dest::Kind::Home: return new HomePage(env, parent);
            case Dest::Kind::Album: return new AlbumPage(env, dest.id, parent);
            case Dest::Kind::Settings:
                if (SettingsSource* source = SettingsSource::find(env)) return new SettingsPage(env.ui, *source, parent);
                break;
            case Dest::Kind::Equalizer: return new EqPage(env, parent);
            default: break;
        }
        (void)env;
        return placeholder(dest, parent);
    };
}

}  // namespace apollo::ui
