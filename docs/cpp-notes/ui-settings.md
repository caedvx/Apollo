# C++ notes: Settings (app/src/apollo/ui/settings, services/.../runtime/app_services)

- An abstract interface with pure virtual functions (`SettingsSource`): the page only knows "read the state, send an
  edit, run an action". `ServicesSettings` implements it over `AppServices`; the tests and the demo implement it
  with a few lines that record calls. `= 0` makes a class abstract, so a missing override is a compile error.
- Plain value structs with `= default` `operator==` (`SettingsState`, `BrainzSettings`): the page re-reads the
  whole state on `changed()` and compares lists (`devices`, `warnings`) to rebuild rows only when they changed.
- Edits as a lambda (`change([on](SettingsState& s) { s.exclusive = on; })`): the C++ form of the old app's
  `onChange(state.copy(exclusive = it))`; `std::function<void(SettingsState&)>` takes any such lambda.
- Finding a collaborator by type (`SettingsSource::find`): `findChild<SettingsSource*>` on the shell, with
  `Qt::FindDirectChildrenOnly`. The source is a QObject child of the shell, so it is deleted with it.
- Deferred call (`ServicesSettings::signOut`): `QMetaObject::invokeMethod(..., Qt::QueuedConnection)` runs the
  sign-out after the click handler returns; doing it at once would delete the button that is still running.
- Session-ending handshake (`AppServices::endSession`): `aboutToEndSession` first, so `main` drops the shell and
  detaches the cover loader while the session still exists, then `session_.reset()`, then `signedOut`.
- Generation counter (`generation_`): every worker job captures the session number it was started for; a result
  for a session that has since ended is dropped on arrival instead of touching the new one.
- Worker then UI thread: keyring writes, the ListenBrainz token check and the import run on `background_`;
  Sync all on `session.work`. Results come back with `invokeMethod(this, lambda, Qt::QueuedConnection)`. Progress
  lines are posted one by one the same way.
- FIFO ordering as a guarantee: `background_` has one thread, so `importOnFirstLaunch()` queued before
  `connectSaved()` finishes first; the import sets the config under the mutex on the worker for that reason.
- `std::function` defaults in an aggregate (`AppOptions::listDevices = alsa_devices::list`): production behaviour by
  default, a lambda in tests, so no test touches the audio hardware, the keyring or real MusicBrainz.
- Wrapping text (`settings::WrapText`): `QTextLayout` makes lines with `createLine()` / `setLineWidth()` until it
  returns an invalid line; the height is the sum of line heights and becomes the implicit height.
- A layout container (`settings::Stack`): children stacked with per-item margins; hidden ones take no room.
  A `laying_` flag stops the re-entry caused by giving a child its width (which changes its height).
- A nested namespace (`apollo::ui::settings`) keeps generic names like `Stack` from clashing with other screens'.
- Raw string with a delimiter (`R"sh( ... )sh"` in the services test): the fake secret-tool script contains `)"`,
  which would end a plain raw string.
- Two parents (`Stack::add`): `setParentItem` only draws the item; `setParent` makes the stack own it (deleted with it,
  visible to `findChild`). Without the QObject parent the rows leaked and the tests could not find them.
- Disconnect in the destructor (`~Stack`, `~SettingsPage`): `~QQuickItem` unparents children, which emits
  `visibleChanged`/`implicitHeightChanged`; by then the derived part is gone, so a slot on it would run on a
  half-destroyed object (Qt asserts). Disconnecting first stops that.
- An import while signed in (`AppServices::reloadImported`): each service re-reads on the thread that owns its data:
  EQ on the UI thread, taste on the taste executor (`TasteService::replace`), the cover index on HiResArt's worker,
  artists on `session.work`. Queuing behind the jobs already there is what keeps them from racing. The taste file is
  read on the import worker right after the copy, before a save of the old scores could land on top of it.
- Merging maps where one side wins (`HiResArt::reloadIndex`): `merged.insert(ours.begin(), ours.end())` skips keys
  already present, so the file's entries stay and only the ones it lacks come from memory.
