include $(sort $(wildcard $(BR2_EXTERNAL_XUMM_PATH)/package/*/*.mk))

# Music player (launcher): SDL2_mixer with its own built-in decoders (dr_mp3, dr_flac,
# stb_vorbis) - Buildroot switches MP3 off and FLAC off without libflac. Later flags win.
SDL2_MIXER_CONF_OPTS += --enable-music-mp3 --enable-music-mp3-drmp3 --disable-music-mp3-mpg123 --enable-music-flac --enable-music-flac-drflac --disable-music-flac-libflac --enable-music-ogg --enable-music-ogg-stb --enable-music-wave --disable-music-midi --disable-music-mod
