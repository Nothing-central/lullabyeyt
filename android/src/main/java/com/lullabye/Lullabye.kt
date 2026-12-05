package com.lullabye

/** Kotlin bindings for the native LullabyeYT Android library. */
object Lullabye {
    init {
        System.loadLibrary("lullabyeyt")
    }

    external fun lbyInit(configJson: String): Int
    external fun lbySearch(query: String, continuation: String?): String
    external fun lbyGetVideo(videoId: String): String
    external fun lbyGetDownloadUrls(videoId: String, preferredItag: Int): String
    external fun lbyGetHome(continuation: String?): String
    external fun lbyGetTrending(continuation: String?): String
    external fun lbyGetPlaylist(playlistId: String, continuation: String?): String
    external fun lbyGetChannel(channelId: String, continuation: String?): String
    external fun lbySearchChannel(
        channelId: String,
        query: String,
        continuation: String?,
    ): String
    external fun lbyGetShorts(channelId: String, continuation: String?): String
    external fun lbyGetPlaylistUrl(url: String, pageToken: String?): String
    external fun lbyDownloadPlaylist(
        url: String,
        quality: String?,
        outDir: String?,
        maxItems: Int,
    ): String
    external fun lbyGetCaptions(videoId: String, langCode: String): String

    /** Resolves formats and may run the bundled JS challenge solver. Call off the UI thread. */
    external fun lbyGetStreams(videoId: String, poToken: String?): String

    /** Solves supplied signature and n challenges. Challenge lists must be JSON arrays of strings. */
    external fun lbySolveChallenges(
        playerJs: String,
        sigChallengesJson: String,
        nChallengesJson: String,
    ): String

    external fun lbyPlayerJsVersion(): String
}
