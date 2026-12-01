#pragma once
// Entry point for Meshtastic's optional modules (Meshtastic 2.8 and later). firmware/build.sh copies this folder
// to src/modules/optional/AioCollar/ in the Meshtastic checkout; Meshtastic's build finds AioCollar.h there and
// calls setupAioCollar() from setupModules(), so no Meshtastic source file has to be edited.

void setupAioCollar();
