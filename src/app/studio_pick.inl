if (journey.screen==Journey::Skins) {
    journey.skins.select(id);
    journey.refresh(budget_context(),rider);
    return;
}
if (journey.screen==Journey::PlaybackMenu) {
    if (journey.playback.open(id)) {
        journey_screen(Journey::Closed);
        camera.reset();
        paused=false;
    }
    return;
}
