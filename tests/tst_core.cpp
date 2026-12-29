#include <QDir>
#include <QFile>
#include <QImage>
#include <QEventLoop>
#include <QSignalSpy>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>

#include <QTimer>

#include "AudioPresets.h"
#include "CollabService.h"
#include "CoverColor.h"
#include "Database.h"
#include "Downloader.h"
#include "GenreService.h"
#include "HomeFeedService.h"
#include "Importer.h"
#include "InnerTube.h"
#include "Jam.h"
#include "LocalScanner.h"
#include "LocalStreamProxy.h"
#include "Lyrics.h"
#include "Matcher.h"
#include "Spotify.h"
#include "SpotifyWeb.h"
#include "Track.h"
#include "TrackModel.h"
#include "YtDlp.h"

#include <QJsonDocument>
#include "UpdateChecker.h"

using namespace Matcher;

class CoreTest : public QObject {
    Q_OBJECT

    // JSON écrit avec des apostrophes (plus lisible dans une chaîne C++), converti ici.
    static QJsonObject json(const char *text)
    {
        return QJsonDocument::fromJson(QByteArray(text).replace('\'', '"')).object();
    }

    static Track input(const QString &yt, const QString &artist, const QString &title, const QString &sp = {})
    {
        Track t;
        t.ytId = yt;
        t.artist = artist;
        t.title = title;
        t.spotifyId = sp;
        return t;
    }

private slots:
    void normalizeStripsAccents()
    {
        QCOMPARE(normalize("Stromae — Alors on Danse!"), QString("stromae alors on danse"));
        QCOMPARE(normalize("Beyoncé & JAY-Z"), QString("beyonce and jay z"));
    }

    void matchKeyStableAcrossSources()
    {
        QCOMPARE(matchKey("Daft Punk", "One More Time"), matchKey("", "Daft Punk - One More Time (Official Video)"));
        QCOMPARE(matchKey("Gims, Vianney", "La même"), matchKey("GIMS", "La Même (feat. Vianney)"));
    }

    void splitUsesTopicChannel()
    {
        QCOMPARE(splitYoutubeTitle("Alors on danse", "Stromae - Topic"), qMakePair(QString("Stromae"), QString("Alors on danse")));
        QCOMPARE(splitYoutubeTitle("Stromae - Papaoutai (Clip Officiel)", "stromaeVEVO"),
                 qMakePair(QString("Stromae"), QString("Papaoutai")));
        QCOMPARE(splitYoutubeTitle("Papaoutai (Afro Soul) - Stromae", "Stromae"),
                 qMakePair(QString("Stromae"), QString("Papaoutai")));
    }

    void prefersOriginalOverLiveAndCover()
    {
        const QList<Candidate> cands{
            {"Daft Punk - One More Time (Live at Alive 2007)", "Daft Punk", 320},
            {"One More Time - Piano Cover", "PianoGuy", 230},
            {"One More Time", "Daft Punk - Topic", 320.4},
            {"Daft Punk - One More Time (Official Video)", "Daft Punk", 322},
        };
        QCOMPARE(best("Daft Punk", "One More Time", 320, cands), 2);
    }

    void keepsRemixWhenRequested()
    {
        const QList<Candidate> cands{{"Artist - Song", "Artist - Topic", 200}, {"Artist - Song (DJ Remix)", "DJ", 260}};
        QCOMPARE(best("Artist", "Song (DJ Remix)", 260, cands), 1);
    }

    void rejectsUnrelated()
    {
        QCOMPARE(best("Daft Punk", "One More Time", 320, {{"Totally different thing", "Someone", 100}}), -1);
    }

    void urls()
    {
        QCOMPARE(videoIdFrom("https://www.youtube.com/watch?v=FGBhQbmPwH8&t=3"), QString("FGBhQbmPwH8"));
        QCOMPARE(videoIdFrom("https://youtu.be/FGBhQbmPwH8"), QString("FGBhQbmPwH8"));
        QCOMPARE(videoIdFrom("daft punk"), QString());
        QCOMPARE(parseSpotifyUrl("https://open.spotify.com/playlist/37i9dQZF1DXcBWIGoYBM5M?si=abc"),
                 qMakePair(QString("playlist"), QString("37i9dQZF1DXcBWIGoYBM5M")));
        QCOMPARE(parseSpotifyUrl("spotify:album:4aawyAB9vmqN3uQ7FjRGTy").first, QString("album"));
        QVERIFY(parseSpotifyUrl("https://youtube.com/playlist?list=x").first.isEmpty());
    }

    void lrcParsing()
    {
        const auto lines = parseLrc("[ar: Vald]\n[offset:+500]\n[00:12.14]C'est tout le poids\n"
                                    "[00:03.79][01:03.00]Je vis dans les abysses\n[00:07.4]La lumière\n[00:20.00]\n");
        QCOMPARE(lines.size(), 5);
        QCOMPARE(lines[0].text, QString("Je vis dans les abysses"));
        QVERIFY(qAbs(lines[0].time - 3.29) < 0.001);  // offset de +500 ms appliqué
        QVERIFY(qAbs(lines[1].time - 6.9) < 0.001);
        QCOMPARE(lines[3].text, QString());  // ligne vide (pause instrumentale) conservée
        QCOMPARE(lines[4].text, QString("Je vis dans les abysses"));
        QCOMPARE(lyricIndexAt(lines, 0), -1);
        QCOMPARE(lyricIndexAt(lines, 7.0), 1);
        QCOMPARE(lyricIndexAt(lines, 500), 4);
        QCOMPARE(Matcher::primaryArtist("VALD & ANGÈLE"), QString("VALD"));
        QCOMPARE(Matcher::primaryArtist("Vald feat. Angèle"), QString("Vald"));
    }

    void listeningStats()
    {
        QTemporaryDir dir;
        Database db;
        QVERIFY(db.open(dir.filePath("s.db"), nullptr));
        const Track a = db.upsertTrack(input("aaaaaaaaaaa", "VALD", "Abysses"));
        const Track b = db.upsertTrack(input("bbbbbbbbbbb", "Vald feat. Angèle", "Désaccordé"));
        const Track c = db.upsertTrack(input("ccccccccccc", "Angèle", "Balance ton quoi"));
        // Commencer un morceau ne compte pas d'écoute.
        db.markStarted(a.id);
        QCOMPARE(db.track(a.id)->playCount, 0);
        QCOMPARE(db.listenStats(0).plays, 0);
        const qint64 row = db.recordPlay(a.id, 80);
        db.updatePlay(row, 140);
        db.recordPlay(a.id, 100);
        db.recordPlay(b.id, 120);
        db.recordPlay(c.id, 90);
        QCOMPARE(db.track(a.id)->playCount, 2);
        const ListenStats st = db.listenStats(0);
        QCOMPARE(st.plays, 4);
        QCOMPARE(st.tracks, 3);
        QCOMPARE(st.seconds, 450.0);
        QCOMPARE(db.topTracks(0, 10).first().track.id, a.id);
        QCOMPARE(db.topTracks(0, 10).first().plays, 2);
        int distinct = 0;
        const auto artists = db.topArtists(0, 10, &distinct);
        QCOMPARE(distinct, 2);  // « VALD » et « Vald feat. Angèle » regroupés
        QCOMPARE(artists.first().plays, 3);
        QCOMPARE(artists.first().tracks, 2);
        QCOMPARE(db.listenStats(nowSecs() + 10).plays, 0);

        // Paroles : à récupérer pour les morceaux en local, puis gardées en base.
        db.setFile(a.id, "/x.opus", "opus", 130, 10, 146);
        QCOMPARE(db.tracksNeedingLyrics(10).size(), 1);
        StoredLyrics l;
        l.status = "found";
        l.synced = "[00:01.00]x";
        db.saveLyrics(a.id, l);
        QCOMPARE(db.lyrics(a.id)->synced, QString("[00:01.00]x"));
        QVERIFY(db.tracksNeedingLyrics(10).isEmpty());
    }

    void parallelPool()
    {
        // Rien à faire : fin immédiate.
        bool all = false;
        runParallel(0, 3, [](int, std::function<void()>) { QFAIL("aucune tâche attendue"); }, [&] { all = true; });
        QVERIFY(all);

        // Tâches terminées immédiatement (morceaux déjà en local) : pas de récursion, tout est traité.
        int doneCount = 0, allCount = 0;
        runParallel(20000, 3, [&](int, std::function<void()> done) { ++doneCount; done(); }, [&] { ++allCount; });
        QCOMPARE(doneCount, 20000);
        QCOMPARE(allCount, 1);

        // Tâches asynchrones : jamais plus de `width` en même temps, toutes terminées une fois.
        int inflight = 0, peak = 0, finished = 0;
        allCount = 0;
        runParallel(
            10, 3,
            [&](int i, std::function<void()> done) {
                peak = qMax(peak, ++inflight);
                QTimer::singleShot(5 + (i % 3) * 5, [&, done] {
                    --inflight;
                    ++finished;
                    done();
                });
            },
            [&] { ++allCount; });
        QVERIFY(QTest::qWaitFor([&] { return allCount == 1; }, 2000));
        QCOMPARE(finished, 10);
        QCOMPARE(peak, 3);
    }

    void jamProtocol()
    {
        // Identifiants venus du réseau : ils servent à nommer des fichiers.
        QVERIFY(Jam::isValidYtId("dQw4w9WgXcQ"));
        QVERIFY(!Jam::isValidYtId("../../etc/x"));
        QVERIFY(!Jam::isValidYtId("--exec=rm -"));
        // Code d'accès : exactement 4 chiffres ; la preuve dépend du code et du défi.
        QVERIFY(Jam::isValidCode("0420"));
        QVERIFY(!Jam::isValidCode("123"));
        QVERIFY(!Jam::isValidCode("12345"));
        QVERIFY(!Jam::isValidCode("12a4"));
        QCOMPARE(Jam::codeProof("1234", "abc"), Jam::codeProof("1234", "abc"));
        QVERIFY(Jam::codeProof("1234", "abc") != Jam::codeProof("1235", "abc"));
        QVERIFY(Jam::codeProof("1234", "abc") != Jam::codeProof("1234", "abd"));
        QVERIFY(!Jam::codeProof("1234", "abc").contains("1234"));
        QVERIFY(!Jam::Item::fromJson({{"yt", "../../../a"}, {"title", "x"}}));
        const auto it = Jam::Item::fromJson({{"yt", "dQw4w9WgXcQ"}, {"title", "T"}, {"thumb", "file:///etc/passwd"}, {"duration", 1e9}});
        QVERIFY(it);
        QVERIFY(it->thumbnail.isEmpty());
        QCOMPARE(it->duration, 86400.0);

        // Position attendue : ancre + temps écoulé ; départ programmé = négative.
        Jam::State st;
        st.items.append(*it);
        st.playing = true;
        st.anchorPos = 10;
        st.anchorTime = 1000;
        QCOMPARE(st.positionAt(3500), 12.5);
        QCOMPARE(st.positionAt(500), 9.5);
        QCOMPARE(st.positionAt(-9000), 0.0);
        st.playing = false;
        QCOMPARE(st.positionAt(99999), 10.0);
        st.waiting = true;
        QCOMPARE(st.positionAt(99999), 0.0);
        QCOMPARE(Jam::State::fromJson(st.toJson()).items.first().ytId, QString("dQw4w9WgXcQ"));

        // Horloge : on retient la mesure à l'aller-retour le plus court.
        Jam::ClockSync clock;
        clock.addSample(1000, 6100, 1200);  // rtt 200 ms : offset 5000 approximatif
        clock.addSample(2000, 7020, 2040);  // rtt 40 ms : offset 5000 précis
        QCOMPARE(clock.rtt(), qint64(40));
        QCOMPARE(clock.offset(), qint64(5000));
    }

    void jamSession()
    {
        JamSession hostS, clientS;
        QVERIFY(!hostS.host("Jam test", "Alice", "12", 0));  // code invalide refusé
        QVERIFY(hostS.host("Jam test", "Alice", "4821", 0));
        QVERIFY(hostS.port() > 0);
        clientS.join(QHostAddress::LocalHost, hostS.port(), "Bob", "4821");
        QVERIFY(QTest::qWaitFor([&] { return clientS.state().members.size() == 2 && !clientS.connecting(); }, 3000));
        QCOMPARE(clientS.state().name, QString("Jam test"));
        QCOMPARE(clientS.myId(), 2);

        // Un invité ajoute des morceaux : le premier démarre, en attente de tout le monde.
        Jam::Item a, b;
        a.ytId = "aaaaaaaaaaa";
        a.title = "A";
        a.duration = 200;
        b.ytId = "bbbbbbbbbbb";
        b.title = "B";
        clientS.add({a, b});
        QVERIFY(QTest::qWaitFor([&] { return clientS.state().items.size() == 2; }, 3000));
        QVERIFY(clientS.state().waiting);
        QCOMPARE(clientS.state().items.first().addedBy, QString("Bob"));
        const qint64 first = clientS.state().current()->id;

        // Doublons refusés : morceau déjà en cours ou à venir, double envoi (double-clic).
        Jam::Item c;
        c.ytId = "ccccccccccc";
        c.title = "C";
        hostS.add({a, c, c});
        clientS.add({b});
        QVERIFY(QTest::qWaitFor([&] { return clientS.state().items.size() == 3; }, 3000));
        QTest::qWait(100);
        QCOMPARE(hostS.state().items.size(), 3);
        QCOMPARE(hostS.state().items.last().ytId, QString("ccccccccccc"));
        hostS.remove(hostS.state().items.last().id);
        QVERIFY(QTest::qWaitFor([&] { return clientS.state().items.size() == 2; }, 3000));

        hostS.reportReady(first);
        QTest::qWait(50);
        QVERIFY(hostS.state().waiting);  // Bob n'est pas encore prêt
        clientS.reportReady(first);
        QVERIFY(QTest::qWaitFor([&] { return !clientS.state().waiting && clientS.state().playing; }, 3000));
        // Départ programmé dans le futur, à la même heure pour tous.
        QVERIFY(clientS.state().anchorTime > Jam::nowMs());

        // Pause par un invité : tout le monde en pause, à la même position.
        QTest::qWait(900);
        clientS.pause();
        QVERIFY(QTest::qWaitFor([&] { return !hostS.state().playing && !clientS.state().playing; }, 3000));
        QVERIFY(hostS.state().anchorPos > 0 && hostS.state().anchorPos < 1);
        QCOMPARE(clientS.state().anchorPos, hostS.state().anchorPos);

        // Saut, puis morceau suivant ; l'horloge est synchronisée (même machine : ~0).
        hostS.seek(42);
        QVERIFY(QTest::qWaitFor([&] { return clientS.state().anchorPos == 42; }, 3000));
        clientS.next();
        QVERIFY(QTest::qWaitFor([&] { return clientS.state().index == 1 && clientS.state().waiting; }, 3000));
        QVERIFY(qAbs(clientS.hostNow() - Jam::nowMs()) < 50);

        // Retrait du morceau en cours : file terminée.
        clientS.remove(clientS.state().current()->id);
        QVERIFY(QTest::qWaitFor([&] { return clientS.state().items.size() == 1 && !clientS.state().current(); }, 3000));

        // L'hôte termine : l'invité est prévenu et sort du Jam.
        QSignalSpy notices(&clientS, &JamSession::notice);
        hostS.leave();
        QVERIFY(QTest::qWaitFor([&] { return clientS.role() == JamSession::None; }, 3000));
        QVERIFY(!notices.isEmpty());
    }

    void jamAccessCode()
    {
        JamSession hostS;
        QVERIFY(hostS.host("Jam privé", "Alice", "4821", 0));
        auto attempt = [&](const QString &code) {
            JamSession guest;
            QSignalSpy notices(&guest, &JamSession::notice);
            guest.join(QHostAddress::LocalHost, hostS.port(), "Intrus", code);
            (void)QTest::qWaitFor([&] { return guest.role() == JamSession::None || !guest.connecting(); }, 3000);
            const bool joined = guest.role() == JamSession::Client && !guest.connecting();
            const QString msg = notices.isEmpty() ? QString() : notices.first().first().toString();
            guest.leave();
            return qMakePair(joined, msg);
        };
        // Mauvais codes : refusés avec le nombre d'essais, sans entrer dans le Jam.
        auto r = attempt("0000");
        QVERIFY(!r.first);
        QVERIFY(r.second.contains("1 sur 3"));
        r = attempt("1111");
        QVERIFY(r.second.contains("2 sur 3"));
        r = attempt("2222");
        QVERIFY(r.second.contains("ne répondra plus"));
        QCOMPARE(hostS.state().members.size(), 1);
        // Adresse bloquée : même le bon code ne passe plus, et l'hôte ne répond rien.
        r = attempt("4821");
        QVERIFY(!r.first);
        QVERIFY(!r.second.contains("Code"));
        QCOMPARE(hostS.state().members.size(), 1);
        // Nouveau Jam : le blocage est levé.
        QVERIFY(hostS.host("Jam privé 2", "Alice", "4821", 0));
        QVERIFY(attempt("4821").first);
    }

    void jamLookupByName()
    {
        QVERIFY(Jam::jamNameMatches("  soirée   CHEZ moi ", "Soirée chez moi"));
        QVERIFY(Jam::jamNameMatches("alex", "Jam de Alex"));
        QVERIFY(!Jam::jamNameMatches("", "Jam de Alex"));
        QVERIFY(!Jam::jamNameMatches("Alexandre", "Jam de Alex"));
        QVERIFY(Jam::isLanAddress(QHostAddress::LocalHost));
        QVERIFY(!Jam::isLanAddress(QHostAddress("8.8.8.8")));

        JamSession hostS, guest;
        QVERIFY(hostS.host("Soirée chez moi", "Alice", "4821", 0));
        auto lookup = [&](const QString &name) {
            QList<Jam::Discovered> result;
            bool done = false;
            const auto c = connect(&guest, &JamSession::lookupFinished, this,
                                   [&](const QString &, const QList<Jam::Discovered> &found) {
                                       result = found;
                                       done = true;
                                   });
            guest.lookup(name);
            (void)QTest::qWaitFor([&] { return done; }, 4000);
            disconnect(c);
            return result;
        };
        // Trouvé par son nom (casse et espaces ignorés) : adresse et port de l'hôte.
        auto found = lookup("soirée CHEZ moi");
        QCOMPARE(found.size(), 1);
        QCOMPARE(found.first().port, hostS.port());
        QCOMPARE(found.first().name, QString("Soirée chez moi"));
        QVERIFY(lookup("Autre Jam").isEmpty());
        // Rejoindre avec l'adresse trouvée.
        guest.join(found.first().address, found.first().port, "Bob", "4821");
        QVERIFY(QTest::qWaitFor([&] { return hostS.state().members.size() == 2; }, 3000));
        guest.leave();
        QVERIFY(QTest::qWaitFor([&] { return hostS.state().members.size() == 1; }, 3000));

        // Appareil bloqué pour mauvais codes : le Jam ne lui répond même plus. (Sur une
        // même machine, la recherche peut arriver par chaque adresse locale : l'intrus
        // se fait bloquer sur toutes, comme un appareil distant sur la sienne.)
        const QStringList addresses = QStringList{"127.0.0.1"} + JamSession::localAddresses();
        for (const QString &addr : addresses)
            for (const char *code : {"0000", "1111", "2222"}) {
                JamSession intruder;
                intruder.join(QHostAddress(addr), hostS.port(), "Intrus", code);
                (void)QTest::qWaitFor([&] { return intruder.role() == JamSession::None; }, 3000);
            }
        QVERIFY(lookup("Soirée chez moi").isEmpty());
        // Nouveau Jam (blocage levé) : « Alex » trouve « Jam de Alex ».
        QVERIFY(hostS.host("Jam de Alex", "Alex", "4821", 0));
        QCOMPARE(lookup("alex").size(), 1);
        hostS.leave();
    }

    void versionCompare()
    {
        QCOMPARE(UpdateChecker::compareVersions("v1.0.0", "1.0.0"), 0);
        QVERIFY(UpdateChecker::compareVersions("v1.0.1", "1.0.0") > 0);
        QVERIFY(UpdateChecker::compareVersions("v1.10.0", "v1.9.9") > 0);  // numérique, pas alphabétique
        QVERIFY(UpdateChecker::compareVersions("v2", "1.9.9") > 0);
        QCOMPARE(UpdateChecker::compareVersions("1.2", "1.2.0"), 0);
        QVERIFY(UpdateChecker::compareVersions("v0.9.0", "1.0.0") < 0);
        QCOMPARE(UpdateChecker::compareVersions("v1.1.0-beta", "1.1.0"), 0);
        QVERIFY(!UpdateChecker::currentVersion().isEmpty());
    }

    void pastedSpotifyLinks()
    {
        // Copie depuis l'application Spotify (Ctrl+A, Ctrl+C) : un lien par ligne, doublons possibles.
        const QString pasted = "https://open.spotify.com/track/4uLU6hMCjMI75M1A2tKUQC?si=1a2b\n"
                               "https://open.spotify.com/intl-fr/track/0VjIjW4GlUZAMYd2vXMi3b\r\n"
                               "spotify:track:4uLU6hMCjMI75M1A2tKUQC\n"
                               "https://open.spotify.com/playlist/2CFaMroNgUoEvzbXdI7BIt\n";
        QCOMPARE(spotifyTrackIds(pasted), QStringList({"4uLU6hMCjMI75M1A2tKUQC", "0VjIjW4GlUZAMYd2vXMi3b"}));
        QVERIFY(spotifyTrackIds("rien à voir").isEmpty());
    }

    void spotifyWebTotp()
    {
        // Secret v61 du lecteur web ; valeurs de référence calculées par une implémentation
        // indépendante (Python) dont le code a été accepté par open.spotify.com/api/token.
        const QList<int> v61{44, 55, 47, 42, 70, 40, 34, 114, 76, 74, 50, 111, 120, 97, 75, 76, 94, 102, 43, 69, 49, 120, 118, 80, 64, 78};
        QCOMPARE(spotifyTotp(v61, 0), QString("204513"));
        QCOMPARE(spotifyTotp(v61, 59), QString("332823"));
        QCOMPARE(spotifyTotp(v61, 1793697517), QString("993659"));
        QCOMPARE(spotifyTotp(v61, 2000000000), QString("952533"));
        // Même fenêtre de 30 s → même code.
        QCOMPARE(spotifyTotp(v61, 1793697510), spotifyTotp(v61, 1793697519));
        QCOMPARE(httpDateSecs("Tue, 03 Nov 2026 10:38:37 GMT"), qint64(1793702317));
        QCOMPARE(httpDateSecs("pas une date"), qint64(0));
    }

    void browserCookieFile()
    {
        // Fichier écrit par yt-dlp (--cookies) : tous les cookies du navigateur.
        const QString jar = "# Netscape HTTP Cookie File\n"
                            "# This file is generated by yt-dlp.  Do not edit.\n\n"
                            ".google.com\tTRUE\t/\tTRUE\t4102444800\tsp_dc\tpas-celui-ci\n"
                            ".spotify.com\tTRUE\t/\tTRUE\t1700000000\tsp_dc\tancien\r\n"
                            "#HttpOnly_.open.spotify.com\tTRUE\t/\tTRUE\t4102444800\tsp_dc\tAQB_valeur\n"
                            ".spotify.com\tTRUE\t/\tTRUE\t4102444800\tsp_key\tautre\n"
                            "notspotify.com\tTRUE\t/\tTRUE\t4102444800\tsp_dc\tpiege\n";
        QCOMPARE(netscapeCookie(jar, "spotify.com", "sp_dc"), QString("AQB_valeur"));
        QVERIFY(netscapeCookie(jar, "spotify.com", "absent").isEmpty());
        QVERIFY(netscapeCookie({}, "spotify.com", "sp_dc").isEmpty());
        QCOMPARE(cleanFileName("AC/DC: Live? <2026>. "), QString("AC DC Live 2026"));
    }

    void ytdlpInstallWithoutCurl()
    {
        // curl absent : la mise à jour doit quand même répondre (échec), pas rester muette.
#ifdef Q_OS_WIN
        QSKIP("Windows trouve curl.exe dans System32 même sans PATH : absence impossible à simuler");
#endif
        QTemporaryDir dir;
        const QByteArray path = qgetenv("PATH");
        qputenv("PATH", "");
        YtDlp yt(dir.path());
        bool called = false, ok = true;
        yt.updateManaged([&](QString, bool success) {
            called = true;
            ok = success;
        });
        qputenv("PATH", path);
        QTRY_VERIFY_WITH_TIMEOUT(called, 20000);
        QVERIFY(!ok);
    }

    void spotifyWebParsing()
    {
        // Empreintes des requêtes dans le code du lecteur web.
        const QString js = "let fT=new aQ.l(\"fetchPlaylist\",\"query\",\"" + QString(64, 'a')
                           + "\",null),pd=new aQ.l('libraryV3', 'query', '" + QString(64, 'b') + "',null);"
                           + "x(\"addToPlaylist\",\"mutation\",\"" + QString(64, 'c') + "\")";
        const auto hashes = pathfinderHashes(js);
        QCOMPARE(hashes.value("fetchPlaylist"), QString(64, 'a'));
        QCOMPARE(hashes.value("libraryV3"), QString(64, 'b'));
        QCOMPARE(hashes.value("addToPlaylist"), QString(64, 'c'));

        // Réponse de fetchPlaylist (forme relevée sur l'API, réduite).
        const auto playlist = json("{"
                       "'__typename': 'Playlist', 'name': 'Ma playlist',"
                       "'content': {'totalCount': 3, 'items': ["
                       "{'itemV2': {'__typename': 'TrackResponseWrapper', 'data': {'__typename': 'Track', 'name': 'Loser',"
                       "'uri': 'spotify:track:7bxaFZ1O3cHkgLKMsdC3xR', 'trackDuration': {'totalMilliseconds': 223069},"
                       "'artists': {'items': [{'profile': {'name': 'Tame Impala'}}, {'profile': {'name': 'Invité'}}]},"
                       "'albumOfTrack': {'name': 'Deadbeat', 'coverArt': {'sources': ["
                       "{'url': 'https://i.scdn.co/64', 'width': 64}, {'url': 'https://i.scdn.co/300', 'width': 300},"
                       "{'url': 'https://i.scdn.co/640', 'width': 640}]}}}}},"
                       "{'itemV2': {'__typename': 'LocalTrackResponseWrapper', 'data': {'__typename': 'LocalTrack', 'name': 'fichier.mp3'}}},"
                       "{'itemV2': {'__typename': 'EpisodeResponseWrapper', 'data': {'__typename': 'Episode', 'name': 'Podcast'}}}"
                       "]}}");
        int total = 0;
        QString name;
        const QList<Track> tracks = pathfinderPlaylistTracks(playlist, &total, &name);
        QCOMPARE(name, QString("Ma playlist"));
        QCOMPARE(total, 3);
        QCOMPARE(tracks.size(), 1);
        QCOMPARE(tracks[0].title, QString("Loser"));
        QCOMPARE(tracks[0].artist, QString("Tame Impala, Invité"));
        QCOMPARE(tracks[0].album, QString("Deadbeat"));
        QCOMPARE(tracks[0].spotifyId, QString("7bxaFZ1O3cHkgLKMsdC3xR"));
        QCOMPARE(tracks[0].thumbnail, QString("https://i.scdn.co/300"));
        QVERIFY(qAbs(tracks[0].duration - 223.069) < 0.001);

        // Titres likés : la durée s'appelle « duration », l'uri est sur l'enveloppe.
        const auto liked = json("{'totalCount': 120, 'items': ["
                       "{'track': {'_uri': 'spotify:track:4uLU6hMCjMI75M1A2tKUQC', 'data': {'__typename': 'Track', 'name': 'Never',"
                       "'duration': {'totalMilliseconds': 213000}, 'artists': {'items': [{'profile': {'name': 'Rick'}}]},"
                       "'albumOfTrack': {'name': 'Album'}}}},"
                       "{'track': {'_uri': 'spotify:track:0000000000000000000000', 'data': {'__typename': 'NotFound'}}}]}");
        const QList<Track> likedTracks = pathfinderLikedTracks(liked, &total);
        QCOMPARE(total, 120);
        QCOMPARE(likedTracks.size(), 1);
        QCOMPARE(likedTracks[0].spotifyId, QString("4uLU6hMCjMI75M1A2tKUQC"));
        QCOMPARE(likedTracks[0].duration, 213.0);

        // Bibliothèque : playlists et « Titres likés » gardés, dossiers et albums ignorés.
        const auto library = json("{'__typename': 'LibraryPage', 'totalCount': 4, 'items': ["
                            "{'item': {'__typename': 'LibraryPseudoPlaylistResponseWrapper', '_uri': 'spotify:collection:tracks',"
                            "'data': {'__typename': 'PseudoPlaylist', 'uri': 'spotify:collection:tracks', 'name': 'Liked Songs', 'count': 42}}},"
                            "{'item': {'__typename': 'PlaylistResponseWrapper', '_uri': 'spotify:playlist:2CFaMroNgUoEvzbXdI7BIt',"
                            "'data': {'__typename': 'Playlist', 'uri': 'spotify:playlist:2CFaMroNgUoEvzbXdI7BIt', 'name': 'Été'}}},"
                            "{'item': {'__typename': 'LibraryFolderResponseWrapper', '_uri': 'spotify:user:x:folder:1',"
                            "'data': {'__typename': 'Folder', 'name': 'Dossier'}}},"
                            "{'item': {'__typename': 'AlbumResponseWrapper', '_uri': 'spotify:album:1', 'data': {'__typename': 'Album'}}}]}");
        const QList<RemotePlaylist> lib = pathfinderLibrary(library, &total);
        QCOMPARE(total, 4);
        QCOMPARE(lib.size(), 2);
        QCOMPARE(lib[0].url, QString("spotify:liked"));
        QCOMPARE(lib[0].count, 42);
        QCOMPARE(lib[1].id, QString("2CFaMroNgUoEvzbXdI7BIt"));
        QCOMPARE(lib[1].title, QString("Été"));
        QCOMPARE(lib[1].url, QString("https://open.spotify.com/playlist/2CFaMroNgUoEvzbXdI7BIt"));
        QCOMPARE(lib[1].count, -1);
    }

    void database()
    {
        QTemporaryDir dir;
        Database db;
        QVERIFY(db.open(dir.filePath("t.db"), nullptr));
        QCOMPARE(db.playlists().size(), 1);
        QVERIFY(!db.deletePlaylist(db.cachePlaylistId()));

        // Réglages : servis depuis la mémoire, mais bien persistés en base.
        QCOMPARE(db.setting("volume", "80"), QString("80"));
        db.setSetting("volume", "55");
        db.setSetting("prefetch", "false");
        db.removeSetting("prefetch");
        {
            Database reopened;
            QVERIFY(reopened.open(dir.filePath("t.db"), nullptr));
            QCOMPARE(reopened.setting("volume"), QString("55"));
            QVERIFY(reopened.settingBool("prefetch", true));
        }
        QVERIFY(db.open(dir.filePath("t.db"), nullptr));

        // Upsert idempotent ; les métadonnées Spotify priment ensuite.
        const Track a = db.upsertTrack(input("abc", "", "ARTIST - Song (Official Video)"));
        const Track b = db.upsertTrack(input("abc", "Artist", "Song", "sp1"));
        QCOMPARE(a.id, b.id);
        QCOMPARE(b.title, QString("Song"));
        QCOMPARE(db.upsertTrack(input("abc", "Chaîne", "Autre")).title, QString("Song"));

        // Correspondance locale par id Spotify ou par clé.
        QCOMPARE(db.findLocalMatch("sp1", "", "")->id, a.id);
        QCOMPARE(db.findLocalMatch({}, "artist", "song")->id, a.id);
        QVERIFY(!db.findLocalMatch({}, "Artist", "Autre chose"));

        // Éviction : jamais un morceau présent dans une playlist personnelle.
        const Track c = db.upsertTrack(input("def", "C", "c"));
        for (const Track &t : {a, c}) {
            db.setFile(t.id, "/nonexistent", "opus", 160, 1000, 0);
            db.markStarted(t.id);
        }
        const qint64 pl = db.createPlaylist("Fav", "user");
        db.addToPlaylist(pl, a.id);
        db.addToPlaylist(pl, a.id);
        const auto cands = db.evictionCandidates();
        QCOMPARE(cands.size(), 1);
        QCOMPARE(cands.first().id, c.id);
        QVERIFY(db.isPinned(a.id));
        // Espace disque : seuls les morceaux présents en local comptent.
        db.upsertTrack(input("zzz", "Z", "pas en local"));
        db.addToPlaylist(pl, db.trackByYt("zzz")->id);
        QCOMPARE(db.playlist(pl)->diskSize, qint64(1000));
        QCOMPARE(db.playlist(db.cachePlaylistId())->diskSize, qint64(2000));
        db.removeFromPlaylist(pl, db.trackByYt("zzz")->id);

        // Recherche locale multi-mots (seulement les morceaux téléchargés).
        QCOMPARE(db.searchLocal("song artist", 10).size(), 1);
        QCOMPARE(db.searchLocal("song inconnu", 10).size(), 0);

        // Doublons : même morceau, ou autre version du même titre (même clé artiste|titre).
        const Track other = db.upsertTrack(input("ghi", "Artist", "Song (Clip officiel)"));
        QCOMPARE(db.playlistsContaining(a.id, Matcher::matchKey(a.artist, a.title)).value(pl, false), true);
        const auto similar = db.playlistsContaining(other.id, Matcher::matchKey(other.artist, other.title));
        QVERIFY(similar.contains(pl));
        QCOMPARE(similar.value(pl), false);
        QVERIFY(!db.playlistsContaining(c.id, {}).contains(pl));  // (seulement dans le cache local)
        Track pastedLink;  // lien YouTube collé : ni titre ni artiste (QString nulles)
        pastedLink.ytId = "jklmnopqrst";
        QVERIFY(db.upsertTrack(pastedLink).id > 0);

        // Réordonnancement.
        db.addToPlaylist(pl, c.id);
        db.moveInPlaylist(pl, c.id, 0);
        QCOMPARE(db.playlistTracks(pl).first().id, c.id);
    }

    void playlistFolders()
    {
        QTemporaryDir dir;
        Paths paths;
        paths.data = dir.filePath("data");
        paths.library = paths.data + "/library";
        paths.covers = paths.data + "/covers";
        paths.bin = paths.data + "/bin";
        paths.db = paths.data + "/f.db";
        for (const QString &d : {paths.library, paths.covers, paths.bin})
            QDir().mkpath(d);
        Database db;
        QVERIFY(db.open(paths.db, nullptr));
        YtDlp yt(paths.bin);
        Downloader dl(&db, &yt, paths);

        // Noms lisibles et valables partout ; « <id>.ext » dans la bibliothèque.
        Track named;
        named.ytId = "abcdefghijk";
        named.artist = "AC/DC";
        named.title = "Back In Black?  ";
        QCOMPARE(Downloader::fileNameFor(named, "opus", false), QString("AC DC - Back In Black [abcdefghijk].opus"));
        QCOMPARE(Downloader::fileNameFor(named, "opus", true), QString("abcdefghijk.opus"));

        const Track t = db.upsertTrack(input("abcdefghijk", "Artist", "Song"));
        const QString libFile = paths.library + "/abcdefghijk.opus";
        {
            QFile f(libFile);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("opus data");
        }
        db.setFile(t.id, libFile, "opus", 160, 9, 0);
        const QString f1 = dir.filePath("Musique/Chill"), f2 = dir.filePath("Musique/Sport");
        const qint64 p1 = db.createPlaylist("Chill", "user"), p2 = db.createPlaylist("Sport", "user");
        db.setPlaylistFolder(p1, f1);
        db.setPlaylistFolder(p2, f2);
        db.setPlaylistFolder(db.cachePlaylistId(), f1);  // ignoré : le cache n'a pas de dossier
        QVERIFY(db.playlist(db.cachePlaylistId())->folder.isEmpty());
        const QString name = "Artist - Song [abcdefghijk].opus";

        // Dans une playlist à dossier : déplacé et renommé.
        QVERIFY(db.tracksToPlace(paths.library).isEmpty());
        db.addToPlaylist(p2, t.id);
        QCOMPARE(db.tracksToPlace(paths.library), QList<qint64>({t.id}));
        QVERIFY(dl.placeFile(t.id));
        QCOMPARE(db.track(t.id)->filePath, f2 + "/" + name);
        QVERIFY(!QFile::exists(libFile));
        // Dans deux playlists à dossier : celle qui vient en premier dans la barre latérale.
        db.addToPlaylist(p1, t.id);
        QVERIFY(dl.placeFile(t.id));
        QCOMPARE(db.track(t.id)->filePath, f1 + "/" + name);
        db.setPlaylistOrder({db.cachePlaylistId(), p2, p1});
        QVERIFY(dl.placeFile(t.id));
        QCOMPARE(db.track(t.id)->filePath, f2 + "/" + name);
        // Un autre fichier porte déjà le nom voulu : jamais écrasé, le morceau ne bouge pas.
        {
            QFile other(f1 + "/" + name);
            QVERIFY(other.open(QIODevice::WriteOnly));
            other.write("fichier de l'utilisateur, à ne pas toucher");
        }
        db.removeFromPlaylist(p2, t.id);
        QVERIFY(!dl.placeFile(t.id));
        QCOMPARE(db.track(t.id)->filePath, f2 + "/" + name);
        QFile::remove(f1 + "/" + name);
        // Retiré des playlists à dossier : retour dans la bibliothèque, sous son nom d'origine.
        db.removeFromPlaylist(p1, t.id);
        QCOMPARE(db.tracksToPlace(paths.library), QList<qint64>({t.id}));  // encore hors de la bibliothèque
        QVERIFY(dl.placeFile(t.id));
        QCOMPARE(db.track(t.id)->filePath, libFile);
        QVERIFY(QFile::exists(libFile));
        QVERIFY(db.tracksToPlace(paths.library).isEmpty());

        // Rangement automatique (celui que déclenchent les changements de playlists).
        QSignalSpy placed(&dl, &Downloader::placementDone);
        db.addToPlaylist(p1, t.id);
        dl.schedulePlacement();
        dl.schedulePlacement();  // regroupé avec le précédent
        QVERIFY(placed.wait(5000));
        QCOMPARE(placed.count(), 1);
        QCOMPARE(placed.first().at(0).toInt(), 1);  // déplacés
        QCOMPARE(placed.first().at(1).toInt(), 0);  // échecs
        QCOMPARE(db.track(t.id)->filePath, f1 + "/" + name);
    }

    void androidFolder()
    {
        const QString base = "content://com.android.externalstorage.documents/tree/", in = "/storage/emulated/0";
        QCOMPARE(androidFolderPath(base + "primary%3AMusic%2FChill%20%25%20%C3%A9t%C3%A9", in), in + "/Music/Chill % été");
        QCOMPARE(androidFolderPath(base + "12AB-34CD%3AMusic", in), QString("/storage/12AB-34CD/Music"));
        QVERIFY(androidFolderPath("content://com.google.android.apps.docs.storage/tree/acc%3D1", in).isEmpty());
        QVERIFY(androidFolderPath(base, in).isEmpty());
    }

    void playlistOrder()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("o.db");
        auto names = [](const Database &db) {
            QStringList out;
            for (const Playlist &p : db.playlists())
                out << p.name;
            return out;
        };
        {
            // Base d'une version précédente : pas de colonne sort_order.
            QSqlDatabase old = QSqlDatabase::addDatabase("QSQLITE", "old");
            old.setDatabaseName(path);
            QVERIFY(old.open());
            QSqlQuery q(old);
            QVERIFY(q.exec("CREATE TABLE playlists (id INTEGER PRIMARY KEY, name TEXT NOT NULL, kind TEXT NOT NULL,"
                           " source_ref TEXT, created_at INTEGER NOT NULL)"));
            QVERIFY(q.exec("INSERT INTO playlists(name, kind, created_at) VALUES ('Cache local', 'cache', 0),"
                           " ('zouk', 'user', 0), ('Ambient', 'user', 0), ('Metal', 'spotify', 0)"));
            old.close();
        }
        QSqlDatabase::removeDatabase("old");

        Database db;
        QVERIFY(db.open(path, nullptr));
        // Migration : l'ordre alphabétique d'avant est conservé, « Cache local » en tête.
        QCOMPARE(names(db), QStringList({"Cache local", "Ambient", "Metal", "zouk"}));
        // Une nouvelle playlist arrive en dernier, pas à sa place alphabétique.
        db.createPlaylist("Bossa", "user");
        QCOMPARE(names(db), QStringList({"Cache local", "Ambient", "Metal", "zouk", "Bossa"}));
        // Nouvel ordre choisi (« Cache local » compris), conservé après réouverture.
        QList<qint64> ids;
        for (const Playlist &p : db.playlists())
            ids.prepend(p.id);
        db.setPlaylistOrder(ids);
        Database reopened;
        QVERIFY(reopened.open(path, nullptr));
        QCOMPARE(names(reopened), QStringList({"Bossa", "zouk", "Metal", "Ambient", "Cache local"}));
    }

    void playlistSyncReorder()
    {
        QTemporaryDir dir;
        Database db;
        QVERIFY(db.open(dir.filePath("r.db"), nullptr));
        const qint64 pl = db.createPlaylist("Titres likés (Spotify)", "spotify", "playlist:liked");
        const Track t1 = db.upsertTrack(input("11111111111", "A", "Old 1"));
        const Track t2 = db.upsertTrack(input("22222222222", "B", "Old 2"));
        const Track tManual = db.upsertTrack(input("33333333333", "C", "Manual extra"));
        db.addToPlaylist(pl, t1.id);
        db.addToPlaylist(pl, t2.id);
        db.addToPlaylist(pl, tManual.id);

        // Nouveau titre liké ajouté en tête lors de la synchro.
        const Track tNew = db.upsertTrack(input("44444444444", "D", "Newly Liked"));
        db.addToPlaylist(pl, tNew.id);
        db.reorderPlaylistTracks(pl, {tNew.id, t1.id, t2.id});

        const QList<Track> got = db.playlistTracks(pl);
        QCOMPARE(got.size(), 4);
        QCOMPARE(got[0].id, tNew.id);
        QCOMPARE(got[1].id, t1.id);
        QCOMPARE(got[2].id, t2.id);
        QCOMPARE(got[3].id, tManual.id);
        QVERIFY(got[0].playlistAddedAt > 0);
        QCOMPARE(got[0].playlistPosition, 1);
    }

    void trackStylesAndGenres()
    {
        // Détection locale par métadonnées.
        const QStringList hard = GenreService::inferFromMetadata("BAD PIGGIES (HARDTEKK)", "Kale Toeter", {});
        QVERIFY(hard.contains("Hardcore"));
        QVERIFY(hard.contains("Énergique"));
        QVERIFY(hard.contains("Agressive"));
        QVERIFY(hard.contains("Rapide"));

        const QStringList phonk = GenreService::inferFromMetadata("Vazio Funk - Slowed", "-Prey, SXID", {});
        QVERIFY(phonk.contains("Phonk"));
        QVERIFY(phonk.contains("Obscur"));

        const QStringList ost = GenreService::inferFromMetadata("Lumière", "Lorien Testard",
                                                                 "Clair Obscur: Expedition 33 (Original Soundtrack)");
        QVERIFY(ost.contains("Gaming / OST"));

        const QStringList lofi = GenreService::inferFromMetadata("Rainy Night", "Chill Artist", "Sleep Beats", {"Lofi chill"});
        QVERIFY(lofi.contains("Chill / Lo-Fi"));
        QVERIFY(lofi.contains("Beat"));

        const QStringList jpop = GenreService::inferFromMetadata("夜に駆ける", "YOASOBI", {});
        QVERIFY(jpop.contains("J-Pop / Anime"));

        // Correspondance des genres iTunes / Deezer.
        const QStringList mapped = GenreService::mapRawGenres({"Electronic", "Techno/House", "Soundtrack"});
        QVERIFY(mapped.contains("Électro"));
        QVERIFY(mapped.contains("Énergique"));
        QVERIFY(mapped.contains("Gaming / OST"));

        // Persistance et protection des choix manuels.
        QTemporaryDir dir;
        Database db;
        QVERIFY(db.open(dir.filePath("g.db"), nullptr));
        const qint64 pl = db.createPlaylist("Mix", "user");
        const Track t1 = db.upsertTrack(input("aaaaaaaaaaa", "Artist", "Track 1"));
        db.addToPlaylist(pl, t1.id);

        db.setTrackStyles(t1.id, {"Électro", "Énergique"}, false);
        QCOMPARE(db.track(t1.id)->styles, QStringList({"Électro", "Énergique"}));

        db.setTrackStyles(t1.id, {"Super motivante", "Hardcore"}, true);
        QVERIFY(db.hasUserStyles(t1.id));
        // L'auto-détection ne doit pas écraser les tags modifiés par l'utilisateur.
        db.setTrackStyles(t1.id, {"Pop"}, false);
        QCOMPARE(db.trackStyles(t1.id), QStringList({"Hardcore", "Super motivante"}));

        const QList<Track> plTracks = db.playlistTracks(pl);
        QCOMPARE(plTracks.size(), 1);
        QCOMPARE(plTracks[0].styles, QStringList({"Hardcore", "Super motivante"}));
        QVERIFY(db.allKnownStyles().contains("Super motivante"));
    }

    void playlistCoversAndRecentTracks()
    {
        QTemporaryDir dir;
        Database db;
        const QString dbPath = dir.filePath("c.db");
        QVERIFY(db.open(dbPath, nullptr));

        const qint64 emptyPl = db.createPlaylist("Vide", "user");
        QVERIFY(db.playlistCoverSources(emptyPl, 4).isEmpty());

        const qint64 mixPl = db.createPlaylist("Mix", "user");
        QList<Track> ts;
        for (int i = 1; i <= 5; ++i) {
            Track t = input(QString("yt00000000%1").arg(i), QString("Art %1").arg(i), QString("Song %1").arg(i));
            t.thumbnail = QString("https://example.com/c%1.jpg").arg(i);
            const Track saved = db.upsertTrack(t);
            ts.append(saved);
            db.addToPlaylist(mixPl, saved.id);
        }
        // Duplique le premier titre / miniature : ne doit pas créer de doublon dans la mosaïque.
        const auto sources = db.playlistCoverSources(mixPl, 4);
        QCOMPARE(sources.size(), 4);
        QCOMPARE(sources[0].first, QString("yt000000001"));
        QCOMPARE(sources[3].first, QString("yt000000004"));

        // Morceaux récents : uniquement ceux avec last_played > 0, triés du plus récent au plus ancien.
        db.markStarted(ts[1].id);
        db.markStarted(ts[3].id);
        {
            QSqlDatabase raw = QSqlDatabase::database("orpheus");
            QSqlQuery q(raw);
            q.prepare("UPDATE tracks SET last_played = ? WHERE id = ?");
            q.addBindValue(1000);
            q.addBindValue(ts[1].id);
            QVERIFY(q.exec());
            q.prepare("UPDATE tracks SET last_played = ? WHERE id = ?");
            q.addBindValue(2000);
            q.addBindValue(ts[3].id);
            QVERIFY(q.exec());
        }
        const QList<Track> rec = db.recentTracks(10);
        QCOMPARE(rec.size(), 2);
        QCOMPARE(rec[0].id, ts[3].id);
        QCOMPARE(rec[1].id, ts[1].id);
    }

    void coverAccentColorExtraction()
    {
        const QColor fallback("#28303A");
        QCOMPARE(extractCoverAccentColor(QImage(), fallback), fallback);

        QImage white(16, 16, QImage::Format_RGB32);
        white.fill(Qt::white);
        const QColor fromWhite = extractCoverAccentColor(white, fallback);
        QVERIFY2(fromWhite.lightnessF() >= 0.17 && fromWhite.lightnessF() <= 0.31,
                 qPrintable(QString::number(fromWhite.lightnessF())));

        QImage black(16, 16, QImage::Format_RGB32);
        black.fill(Qt::black);
        const QColor fromBlack = extractCoverAccentColor(black, fallback);
        QVERIFY2(fromBlack.lightnessF() >= 0.17 && fromBlack.lightnessF() <= 0.31,
                 qPrintable(QString::number(fromBlack.lightnessF())));

        QImage red(16, 16, QImage::Format_RGB32);
        red.fill(QColor(255, 30, 30));
        const QColor fromRed = extractCoverAccentColor(red, fallback);
        QVERIFY(fromRed.hue() < 25 || fromRed.hue() > 335);
        QVERIFY(fromRed.hslSaturationF() <= 0.60);
        QVERIFY(fromRed.lightnessF() >= 0.17 && fromRed.lightnessF() <= 0.31);

        QCOMPARE(extractCoverAccentColorFromFile("/nonexistent/orpheus_cover.jpg", fallback), fallback);
    }

    void localScannerMetadataAndId()
    {
        const QString id1 = LocalScanner::trackIdForPath("/storage/emulated/0/Download/Spotube/test.m4a");
        const QString id2 = LocalScanner::trackIdForPath("/storage/emulated/0/Download//Spotube/test.m4a");
        QVERIFY(id1.startsWith(QLatin1String("local_")));
        QVERIFY(!id1.contains(':'));
        QCOMPARE(id1.size(), 22);
        QCOMPARE(id1, id2);

        QVERIFY(LocalScanner::isAudioExtension("MP3"));
        QVERIFY(LocalScanner::isAudioExtension("m4a"));
        QVERIFY(!LocalScanner::isAudioExtension("txt"));
        QCOMPARE(LocalScanner::codecFromMimeOrExt("audio/mp4", "/x/a.bin"), QStringLiteral("m4a"));
        QCOMPARE(LocalScanner::codecFromMimeOrExt("audio/mpeg", "/x/a.bin"), QStringLiteral("mp3"));
        QCOMPARE(LocalScanner::codecFromMimeOrExt("", "/x/a.FLAC"), QStringLiteral("flac"));

        LocalScanner::ScannedTrack t;
        t.filePath = "/storage/emulated/0/Download/Ray Charles - What A Wonderful World.mp3";
        t.title = "Ray Charles - What A Wonderful World";
        t.artist = "<unknown>";
        t.album = "Download";
        t.codec = "audio/mpeg";
        LocalScanner::normalizeMetadata(t);
        QCOMPARE(t.artist, QStringLiteral("Ray Charles"));
        QCOMPARE(t.title, QStringLiteral("What A Wonderful World"));
        QCOMPARE(t.album, QString());
        QCOMPARE(t.codec, QStringLiteral("mp3"));

        const QString sampleJson = R"([
            {"path":"/storage/emulated/0/Download/Spotube/bad guy.m4a","title":"bad guy","artist":"Billie Eilish","album":"WWAFAWDWG","duration":194.1,"size":3187284,"mime":"audio/mp4"},
            {"path":"/storage/emulated/0/Download/tiny.mp3","title":"tiny","artist":"","album":"","duration":1.0,"size":100,"mime":"audio/mpeg"}
        ])";
        const auto parsed = LocalScanner::parseAndroidJson(sampleJson);
        QCOMPARE(parsed.size(), 1);
        QCOMPARE(parsed.first().title, QStringLiteral("bad guy"));
        QCOMPARE(parsed.first().artist, QStringLiteral("Billie Eilish"));
        QCOMPARE(parsed.first().codec, QStringLiteral("m4a"));
    }

    void localScannerSyncAndSafety()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString dl = dir.path() + "/Download";
        const QString spotube = dl + "/Spotube";
        const QString music = dir.path() + "/Music";
        const QString hidden = dl + "/.hidden";
        QVERIFY(QDir().mkpath(spotube));
        QVERIFY(QDir().mkpath(music));
        QVERIFY(QDir().mkpath(hidden));

        auto writeBytes = [](const QString &path, int n) {
            QFile f(path);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(QByteArray(n, 'a'));
            f.close();
        };
        const QString f1 = spotube + "/Billie Eilish - bad guy.m4a";
        const QString f2 = dl + "/Ray Charles - What A Wonderful World.mp3";
        const QString f3 = music + "/HEAVEN FUNK.m4a";
        const QString fManaged = music + "/ManagedTrack.m4a";
        writeBytes(f1, 20000);
        writeBytes(f2, 20000);
        writeBytes(f3, 20000);
        writeBytes(fManaged, 20000);
        writeBytes(dl + "/notes.txt", 20000);
        writeBytes(dl + "/tiny.mp3", 1024);
        writeBytes(hidden + "/secret.mp3", 20000);

        Database db;
        QString err;
        QVERIFY2(db.open(dir.path() + "/orpheus.db", &err), qPrintable(err));

        // Fichier déjà géré par Orpheus : doit être ignoré par le scanner.
        Track yt;
        yt.ytId = "dQw4w9WgXcQ";
        yt.title = "Managed";
        yt.artist = "Bot";
        const Track savedYt = db.upsertTrack(yt);
        db.setFile(savedYt.id, fManaged, "opus", 128, 20000, 180);

        const auto scanned = LocalScanner::scanDirectories({dl, music});
        QCOMPARE(scanned.size(), 4);  // f1, f2, f3, fManaged (txt/tiny/hidden exclus)

        const auto res1 = LocalScanner::syncTracks(db, scanned);
        QVERIFY(res1.playlistId > 0);
        QCOMPARE(res1.total, 3);
        QCOMPARE(res1.added, 3);
        QCOMPARE(res1.removed, 0);

        const auto pl = db.playlist(res1.playlistId);
        QVERIFY(pl.has_value());
        QCOMPARE(pl->name, QStringLiteral("Fichiers locaux"));
        QCOMPARE(pl->kind, QStringLiteral("local"));
        QCOMPARE(pl->sourceRef, QStringLiteral("device"));
        QCOMPARE(db.deletePlaylist(res1.playlistId), false);

        const QList<Track> tracks = db.playlistTracks(res1.playlistId);
        QCOMPARE(tracks.size(), 3);
        for (const Track &t : tracks) {
            QVERIFY(t.isDeviceLocal());
            QCOMPARE(t.state, QStringLiteral("ready"));
        }

        // Sécurité : ni rangement ni éviction ne doivent toucher les fichiers local_.
        const QString libDir = dir.path() + "/orpheus_lib";
        QVERIFY(QDir().mkpath(libDir));
        QCOMPARE(db.tracksToPlace(libDir).contains(tracks.first().id), false);
        for (const Track &c : db.evictionCandidates())
            QVERIFY(!c.isDeviceLocal());

        // Idempotence.
        const auto res2 = LocalScanner::syncTracks(db, scanned);
        QCOMPARE(res2.playlistId, res1.playlistId);
        QCOMPARE(res2.total, 3);
        QCOMPARE(res2.added, 0);
        QCOMPARE(res2.removed, 0);

        // Suppression externe d'un fichier : retiré de la playlist, les autres restent intacts.
        QVERIFY(QFile::remove(f2));
        const auto res3 = LocalScanner::syncTracks(db, LocalScanner::scanDirectories({dl, music}));
        QCOMPARE(res3.total, 2);
        QCOMPARE(res3.added, 0);
        QCOMPARE(res3.removed, 1);
        QVERIFY(QFileInfo::exists(f1));
        QVERIFY(QFileInfo::exists(f3));
    }

    void updateCheckerBuildComparisonAndManifest()
    {
        QVERIFY(UpdateChecker::isRemoteNewer("1.3.8", "abc1234", 100, "1.3.7", "def5678", 200));
        QVERIFY(!UpdateChecker::isRemoteNewer("1.3.6", "abc1234", 300, "1.3.7", "def5678", 200));
        QVERIFY(!UpdateChecker::isRemoteNewer("1.3.7", "abc1234", 300, "1.3.7", "ABC1234", 200));
        QVERIFY(UpdateChecker::isRemoteNewer("1.3.7", "bbb2222", 250, "1.3.7", "aaa1111", 200));
        QVERIFY(!UpdateChecker::isRemoteNewer("1.3.7", "bbb2222", 150, "1.3.7", "aaa1111", 200));
        QVERIFY(UpdateChecker::isRemoteNewer("1.3.7", "bbb2222", 0, "1.3.7", "", 0));

        const QByteArray validJson =
            "{"
            "\"version\":\"1.3.7\","
            "\"commit\":\"5991e5c\","
            "\"buildTime\":1798290000,"
            "\"publishedAt\":\"2026-12-26T14:00:00Z\","
            "\"apkUrl\":\"https://github.com/tristanrouxdev/Orpheus/releases/download/latest-master/Orpheus-android-arm64.apk\","
            "\"releaseUrl\":\"https://github.com/tristanrouxdev/Orpheus/releases/tag/latest-master\","
            "\"notes\":\"- feat: auto-detect local audio\""
            "}";
        const auto m = UpdateChecker::parseManifestJson(validJson);
        QVERIFY(m.valid);
        QCOMPARE(m.version, QStringLiteral("1.3.7"));
        QCOMPARE(m.commit, QStringLiteral("5991e5c"));
        QCOMPARE(m.buildTime, qint64(1798290000));
        QVERIFY(m.apkUrl.startsWith(QLatin1String("https://github.com/")));
        QVERIFY(m.publishedAt.isValid());
        QCOMPARE(m.notes, QStringLiteral("- feat: auto-detect local audio"));

        // URL non-GitHub : doit être rejetée.
        const QByteArray unsafeJson =
            "{\"version\":\"1.3.8\",\"apkUrl\":\"https://evil.example/Orpheus.apk\"}";
        QVERIFY(!UpdateChecker::parseManifestJson(unsafeJson).valid);
        QVERIFY(!UpdateChecker::parseManifestJson("not json").valid);
    }

    void collabDatabaseAndInviteParsing()
    {
        // Validation relais
        QVERIFY(CollabService::isValidRelayUrl("https://orpheus-collab.example.workers.dev"));
        QVERIFY(CollabService::isValidRelayUrl("http://127.0.0.1:8787"));
        QVERIFY(CollabService::isValidRelayUrl("http://192.168.1.10:8787"));
        QVERIFY(!CollabService::isValidRelayUrl("http://evil.example"));
        QVERIFY(!CollabService::isValidRelayUrl("ftp://example.com"));

        // Parsing des 3 formats d'invitation
        const auto inv1 = CollabService::parseInvite(
            "orpheus://collab?id=abc123def456&token=0123456789abcdef0123456789abcdef&relay=https%3A%2F%2Frelay.example.workers.dev");
        QVERIFY(inv1.valid);
        QCOMPARE(inv1.collabId, QStringLiteral("abc123def456"));
        QCOMPARE(inv1.editToken, QStringLiteral("0123456789abcdef0123456789abcdef"));
        QCOMPARE(inv1.relayUrl, QStringLiteral("https://relay.example.workers.dev"));

        const auto inv2 = CollabService::parseInvite(
            "https://relay.example.workers.dev/join/abc123def456#0123456789abcdef0123456789abcdef");
        QVERIFY(inv2.valid);
        QCOMPARE(inv2.collabId, QStringLiteral("abc123def456"));
        QCOMPARE(inv2.relayUrl, QStringLiteral("https://relay.example.workers.dev"));

        const auto inv3 = CollabService::parseInvite(
            "orpheus-collab:abc123def456:0123456789abcdef0123456789abcdef",
            "https://default.example.workers.dev");
        QVERIFY(inv3.valid);
        QCOMPARE(inv3.relayUrl, QStringLiteral("https://default.example.workers.dev"));

        QVERIFY(!CollabService::parseInvite("https://relay.example.workers.dev/join/short#bad").valid);
        QVERIFY(!CollabService::parseInvite("orpheus://collab?id=abc123def456").valid);

        QCOMPARE(CollabService::buildInviteUrl("https://relay.example.workers.dev/", "abc123def456",
                                               "0123456789abcdef0123456789abcdef"),
                 QStringLiteral("https://relay.example.workers.dev/join/abc123def456#0123456789abcdef0123456789abcdef"));

        // Persistence SQLite : collab_playlists, added_by, pending ops, replacePlaylistTracksOrder
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Database db;
        QString err;
        QVERIFY(db.open(dir.path() + "/collab.db", &err));

        const qint64 pid = db.createPlaylist("Soirée", "collab", "collab:abc123def456");
        CollabMeta meta;
        meta.playlistId = pid;
        meta.relayUrl = "https://relay.example.workers.dev";
        meta.collabId = "abc123def456";
        meta.editToken = "0123456789abcdef0123456789abcdef";
        meta.version = 3;
        meta.members = {"Alice", "Bob"};
        meta.lastSynced = 12345;
        db.upsertCollabMeta(meta);

        const auto loadedMeta = db.collabMeta(pid);
        QVERIFY(loadedMeta.has_value());
        QCOMPARE(loadedMeta->collabId, QStringLiteral("abc123def456"));
        QCOMPARE(loadedMeta->version, qint64(3));
        QCOMPARE(loadedMeta->members, QStringList({"Alice", "Bob"}));
        QCOMPARE(db.collabPlaylistByRemoteId("abc123def456").value_or(0), pid);

        Track t1; t1.ytId = "aaaaaaaaaaa"; t1.title = "One"; t1.artist = "Art A";
        Track t2; t2.ytId = "bbbbbbbbbbb"; t2.title = "Two"; t2.artist = "Art B";
        const Track s1 = db.upsertTrack(t1);
        const Track s2 = db.upsertTrack(t2);
        db.addToPlaylist(pid, s1.id, "Alice");
        db.addToPlaylist(pid, s2.id, "Bob");

        const QList<Track> pts = db.playlistTracks(pid);
        QCOMPARE(pts.size(), 2);
        QCOMPARE(pts[0].playlistAddedBy, QStringLiteral("Alice"));
        QCOMPARE(pts[1].playlistAddedBy, QStringLiteral("Bob"));

        const auto pl = db.playlist(pid);
        QVERIFY(pl.has_value());
        QCOMPARE(pl->kind, QStringLiteral("collab"));
        QCOMPARE(pl->collabMembers, QStringList({"Alice", "Bob"}));
        QCOMPARE(pl->collabVersion, qint64(3));
        QCOMPARE(pl->toMap().value("isCollab").toBool(), true);

        // Réordonnancement via replacePlaylistTracksOrder
        db.replacePlaylistTracksOrder(pid, {{s2.id, "Bob"}, {s1.id, "Alice"}});
        const QList<Track> reordered = db.playlistTracks(pid);
        QCOMPARE(reordered.size(), 2);
        QCOMPARE(reordered[0].ytId, QStringLiteral("bbbbbbbbbbb"));
        QCOMPARE(reordered[0].playlistAddedBy, QStringLiteral("Bob"));

        // File d'opérations hors-ligne
        db.enqueueCollabOp(pid, "op1", "{\"opId\":\"op1\",\"type\":\"add\"}");
        db.enqueueCollabOp(pid, "op1", "{\"opId\":\"op1\",\"type\":\"add\"}"); // doublon ignoré
        db.enqueueCollabOp(pid, "op2", "{\"opId\":\"op2\",\"type\":\"remove\"}");
        QCOMPARE(db.pendingCollabOps(pid).size(), 2);
        db.clearCollabOps(pid, {"op1"});
        QCOMPARE(db.pendingCollabOps(pid).size(), 1);
        QCOMPARE(db.pendingCollabOps(pid).first().opId, QStringLiteral("op2"));
    }

    void homeFeedLocalAndParsers()
    {
        const QByteArray dzTracksJson =
            "{\"data\":[{\"title\":\"Birds\",\"duration\":210,"
            "\"artist\":{\"name\":\"Billie Eilish\"},"
            "\"album\":{\"title\":\"HIT ME\",\"cover_medium\":\"https://cdn.example/c.jpg\"}}]}";
        const QList<Track> dzTracks = HomeFeedService::parseDeezerTracks(dzTracksJson);
        QCOMPARE(dzTracks.size(), 1);
        QCOMPARE(dzTracks[0].title, QStringLiteral("Birds"));
        QCOMPARE(dzTracks[0].artist, QStringLiteral("Billie Eilish"));
        QCOMPARE(dzTracks[0].thumbnail, QStringLiteral("https://cdn.example/c.jpg"));

        const QByteArray dzAlbumsJson =
            "{\"data\":[{\"id\":101,\"title\":\"Old Alb\",\"release_date\":\"2022-01-01\",\"record_type\":\"album\","
            "\"artist\":{\"name\":\"A\"},\"cover_medium\":\"https://cdn.example/old.jpg\"},"
            "{\"id\":202,\"title\":\"New Single\",\"release_date\":\"2026-11-15\",\"record_type\":\"single\","
            "\"artist\":{\"name\":\"B\"},\"cover_medium\":\"https://cdn.example/new.jpg\"}]}";
        const QVariantList dzAlbums = HomeFeedService::parseDeezerAlbums(dzAlbumsJson);
        QCOMPARE(dzAlbums.size(), 2);
        const QVariantMap latest = HomeFeedService::pickLatestRelease(dzAlbums);
        QCOMPARE(latest.value("title").toString(), QStringLiteral("New Single"));
        QCOMPARE(latest.value("kind").toString(), QStringLiteral("Single"));

        const QByteArray appleJson =
            "{\"feed\":{\"results\":[{\"name\":\"Top Alb\",\"artistName\":\"Star\","
            "\"releaseDate\":\"2026-12-01\",\"artworkUrl100\":\"https://is1-ssl.mzstatic.com/image/100x100bb.jpg\"}]}}";
        const QVariantList appleAlbums = HomeFeedService::parseAppleRssAlbums(appleJson);
        QCOMPARE(appleAlbums.size(), 1);
        QVERIFY(appleAlbums[0].toMap().value("cover").toString().contains("300x300bb"));

        // Mix, albums, artistes favoris et file DJ (aucun doublon, artistes alternés, prêts en tête)
        QList<Track> lib;
        Track a1; a1.id = 1; a1.ytId = "11111111111"; a1.title = "S1"; a1.artist = "ArtA"; a1.album = "AlbX"; a1.state = "ready"; a1.styles = {"Pop"};
        Track a2; a2.id = 2; a2.ytId = "22222222222"; a2.title = "S2"; a2.artist = "ArtA"; a2.album = "AlbX"; a2.state = "remote"; a2.styles = {"Pop"};
        Track b1; b1.id = 3; b1.ytId = "33333333333"; b1.title = "S3"; b1.artist = "ArtB"; b1.album = "AlbY"; b1.state = "ready"; b1.styles = {"Pop"};
        lib << a1 << a2 << b1;

        const QVariantList mixes = HomeFeedService::buildLocalMixes(lib, nullptr);
        QVERIFY(!mixes.isEmpty());
        QCOMPARE(mixes.first().toMap().value("title").toString(), QStringLiteral("Mix Pop"));

        const QVariantList albums = HomeFeedService::buildLocalAlbums(lib, nullptr);
        QCOMPARE(albums.size(), 1);
        QCOMPARE(albums.first().toMap().value("title").toString(), QStringLiteral("AlbX"));

        const QVariantList favArts = HomeFeedService::buildFavoriteArtists({}, lib, nullptr);
        QCOMPARE(favArts.size(), 2);
        QCOMPARE(favArts.first().toMap().value("name").toString(), QStringLiteral("ArtA"));

        const QList<Track> dj = HomeFeedService::buildDjQueue("mix", lib, lib, {}, {});
        QCOMPARE(dj.size(), 3);
        QCOMPARE(dj[0].state, QStringLiteral("ready"));
        QCOMPARE(dj[1].state, QStringLiteral("ready"));
        QVERIFY(dj[0].artist != dj[1].artist);
        QCOMPARE(dj[2].state, QStringLiteral("remote"));
    }

    void innerTubeParsing()
    {
        QCOMPARE(InnerTube::parseDurationText("3:33"), 213.0);
        QCOMPARE(InnerTube::parseDurationText("1:02:15"), 3735.0);
        QCOMPARE(InnerTube::parseDurationText("live"), 0.0);

        QCOMPARE(InnerTube::extractPlaylistId("https://www.youtube.com/playlist?list=PL1234567890"),
                 QStringLiteral("PL1234567890"));
        QCOMPARE(InnerTube::extractPlaylistId("VLPLabcdef"), QStringLiteral("PLabcdef"));
        QCOMPARE(InnerTube::extractPlaylistId("PLrawId"), QStringLiteral("PLrawId"));

        const QByteArray searchJson =
            "{\"contents\":{\"twoColumnSearchResultsRenderer\":{\"primaryContents\":{"
            "\"sectionListRenderer\":{\"contents\":[{\"itemSectionRenderer\":{\"contents\":["
            "{\"videoRenderer\":{\"videoId\":\"dQw4w9WgXcQ\","
            "\"title\":{\"runs\":[{\"text\":\"Rick Astley - Never Gonna Give You Up\"}]},"
            "\"ownerText\":{\"runs\":[{\"text\":\"Rick Astley\"}]},"
            "\"lengthText\":{\"simpleText\":\"3:33\"}}},"
            "{\"videoRenderer\":{\"videoId\":\"12345678901\","
            "\"title\":{\"simpleText\":\"[Deleted video]\"},"
            "\"ownerText\":{\"runs\":[{\"text\":\"Nobody\"}]}}}"
            "]}}]}}}}}";
        QList<Track> tracks;
        QList<Candidate> raws;
        InnerTube::parseSearchJson(searchJson, 10, &tracks, &raws);
        QCOMPARE(tracks.size(), 1);
        QCOMPARE(tracks[0].ytId, QStringLiteral("dQw4w9WgXcQ"));
        QCOMPARE(tracks[0].artist, QStringLiteral("Rick Astley"));
        QCOMPARE(tracks[0].title, QStringLiteral("Never Gonna Give You Up"));
        QCOMPARE(tracks[0].duration, 213.0);
        QCOMPARE(raws.size(), 1);

        const QByteArray plJson =
            "{\"metadata\":{\"playlistMetadataRenderer\":{\"title\":\"My iOS Mix\"}},"
            "\"contents\":{\"items\":["
            "{\"playlistVideoRenderer\":{\"videoId\":\"abcdefghijk\","
            "\"title\":{\"runs\":[{\"text\":\"Daft Punk - Get Lucky\"}]},"
            "\"shortBylineText\":{\"runs\":[{\"text\":\"Daft Punk\"}]},"
            "\"lengthSeconds\":\"248\"}},"
            "{\"continuationItemRenderer\":{\"continuationEndpoint\":"
            "{\"continuationCommand\":{\"token\":\"NEXT_TOKEN\"}}}}"
            "]}}";
        const auto page = InnerTube::parsePlaylistJson(plJson);
        QCOMPARE(page.title, QStringLiteral("My iOS Mix"));
        QCOMPARE(page.tracks.size(), 1);
        QCOMPARE(page.tracks[0].ytId, QStringLiteral("abcdefghijk"));
        QCOMPARE(page.tracks[0].duration, 248.0);
        QCOMPARE(page.continuation, QStringLiteral("NEXT_TOKEN"));

        // Doit choisir audio/mp4 de plus haut bitrate (itag 140) et ignorer webm/opus.
        const QByteArray playerJson =
            "{\"playabilityStatus\":{\"status\":\"OK\"},"
            "\"videoDetails\":{\"title\":\"Test Song\",\"author\":\"Test Artist\",\"lengthSeconds\":\"213\"},"
            "\"streamingData\":{\"adaptiveFormats\":["
            "{\"itag\":251,\"mimeType\":\"audio/webm; codecs=\\\"opus\\\"\",\"averageBitrate\":160000,\"url\":\"https://example.com/opus.webm\"},"
            "{\"itag\":139,\"mimeType\":\"audio/mp4; codecs=\\\"mp4a.40.5\\\"\",\"averageBitrate\":48800,\"url\":\"https://example.com/low.m4a\"},"
            "{\"itag\":140,\"mimeType\":\"audio/mp4; codecs=\\\"mp4a.40.2\\\"\",\"averageBitrate\":129500,\"url\":\"https://example.com/high.m4a\"}"
            "]}}";
        const auto st = InnerTube::parsePlayerJson(playerJson, "TestUA");
        QCOMPARE(st.url, QStringLiteral("https://example.com/high.m4a"));
        QCOMPARE(st.ext, QStringLiteral("m4a"));
        QCOMPARE(st.codec, QStringLiteral("aac"));
        QVERIFY(!st.isHls);
        QCOMPARE(st.duration, 213.0);

        const QByteArray hlsJson =
            "{\"playabilityStatus\":{\"status\":\"OK\"},"
            "\"videoDetails\":{\"title\":\"Live\",\"author\":\"Band\",\"lengthSeconds\":\"0\"},"
            "\"streamingData\":{\"hlsManifestUrl\":\"https://example.com/live.m3u8\"}}";
        const auto hls = InnerTube::parsePlayerJson(hlsJson, "TestUA");
        QCOMPARE(hls.url, QStringLiteral("https://example.com/live.m3u8"));
        QVERIFY(hls.isHls);

        const QByteArray errJson =
            "{\"playabilityStatus\":{\"status\":\"UNPLAYABLE\",\"reason\":\"Video unavailable\"}}";
        const auto bad = InnerTube::parsePlayerJson(errJson, "TestUA");
        QVERIFY(bad.url.isEmpty());
        QCOMPARE(bad.error, QStringLiteral("Video unavailable"));
    }

    void iosUpdateManifest()
    {
        const QByteArray json =
            "{\"version\":\"1.3.7\",\"commit\":\"abc1234\",\"buildTime\":1700000000,"
            "\"ipaUrl\":\"https://github.com/tristanrouxdev/Orpheus/releases/download/latest-master/Orpheus-ios-arm64.ipa\","
            "\"releaseUrl\":\"https://github.com/tristanrouxdev/Orpheus/releases/tag/latest-master\","
            "\"notes\":\"iOS build\"}";
        const auto info = UpdateChecker::parseManifestJson(json);
        QVERIFY(info.valid);
        QCOMPARE(info.version, QStringLiteral("1.3.7"));
        QVERIFY(info.apkUrl.endsWith(QLatin1String("Orpheus-ios-arm64.ipa")));
    }

    void audioPresetsFilterChain()
    {
        QCOMPARE(AudioPresets::normalizeEqPreset("BASS"), QStringLiteral("bass"));
        QCOMPARE(AudioPresets::normalizeEqPreset("unknown"), QStringLiteral("flat"));
        QVERIFY(AudioPresets::eqPresets().size() >= 6);
        QVERIFY(AudioPresets::buildMpvFilterChain("flat", false).isEmpty());
        const QString normOnly = AudioPresets::buildMpvFilterChain("flat", true);
        QVERIFY(normOnly.contains("dynaudnorm"));
        const QString bassNorm = AudioPresets::buildMpvFilterChain("bass", true);
        QVERIFY(bassNorm.contains("equalizer=f=60"));
        QVERIFY(bassNorm.contains("dynaudnorm"));
        const QString night = AudioPresets::buildMpvFilterChain("night", false);
        QVERIFY(night.contains("dynaudnorm"));
    }

    void coverColorCacheAndScaledRead()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString p = dir.path() + "/cover.png";
        QImage img(128, 128, QImage::Format_RGB32);
        img.fill(QColor(220, 40, 60));
        QVERIFY(img.save(p));

        clearCoverColorCache();
        const QColor c1 = extractCoverAccentColorFromFile(p);
        QVERIFY(c1.isValid());
        const QColor c2 = extractCoverAccentColorFromFile(p);
        QCOMPARE(c1, c2);
        clearCoverColorCache();
    }

    void databaseOptimizationAndMaintenance()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Database db;
        QString err;
        QVERIFY2(db.open(dir.path() + "/opt.db", &err), qPrintable(err));

        const qint64 pid1 = db.createPlaylist("P1", "user");
        const qint64 pid2 = db.createPlaylist("P2", "user");
        Track t1 = db.upsertTrack(input("aaaaaaaaaaa", "Artist A", "Song One"));
        Track t2 = db.upsertTrack(input("bbbbbbbbbbb", "Artist B", "Song Two"));
        db.addToPlaylist(pid1, t1.id);
        db.addToPlaylist(pid1, t2.id);
        db.addToPlaylist(pid2, t2.id);

        const auto p1 = db.playlist(pid1);
        QVERIFY(p1.has_value());
        QCOMPARE(p1->name, QStringLiteral("P1"));
        QCOMPARE(p1->trackCount, 2);
        QVERIFY(!db.playlist(999999).has_value());

        const auto allCovers = db.allPlaylistCoverSources(4);
        QCOMPARE(allCovers.value(pid1).size(), 2);
        QCOMPARE(allCovers.value(pid2).size(), 1);

        const auto marks = db.playlistTrackMarks(pid1);
        QVERIFY(marks.first.contains(t1.id));
        QVERIFY(marks.first.contains(t2.id));
        QVERIFY(marks.second.contains(matchKey("Artist A", "Song One")));

        // Injecte un match_cache vieux de 100 jours et un job fini vieux de 40 jours.
        const qint64 oldTs = nowSecs() - 100 * 86400;
        const qint64 recentTs = nowSecs() - 86400;
        {
            QSqlDatabase sq = QSqlDatabase::database("orpheus");
            QSqlQuery q(sq);
            q.prepare("INSERT INTO match_cache(key, yt_id, created_at) VALUES (?, ?, ?)");
            q.addBindValue("old:key"); q.addBindValue("aaaaaaaaaaa"); q.addBindValue(oldTs);
            QVERIFY(q.exec());
            q.addBindValue("new:key"); q.addBindValue("bbbbbbbbbbb"); q.addBindValue(recentTs);
            QVERIFY(q.exec());
            QVERIFY(q.exec(QStringLiteral("INSERT INTO import_jobs(source, name, status, created_at) VALUES ('yt', 'OldJob', 'done', %1)").arg(oldTs)));
            QVERIFY(q.exec(QStringLiteral("INSERT INTO import_jobs(source, name, status, created_at) VALUES ('yt', 'NewJob', 'done', %1)").arg(recentTs)));
        }
        db.maintenance(true);
        QSqlQuery check(QSqlDatabase::database("orpheus"));
        QVERIFY(check.exec("SELECT COUNT(*) FROM match_cache"));
        QVERIFY(check.next());
        QCOMPARE(check.value(0).toInt(), 1);
        QVERIFY(check.exec("SELECT COUNT(*) FROM import_jobs"));
        QVERIFY(check.next());
        QCOMPARE(check.value(0).toInt(), 1);
        QCOMPARE(db.playlist(pid1)->trackCount, 2);
    }

    void securityHardeningChecks()
    {
        // Rejet des URLs de relais avec identifiants intégrés (userInfo).
        QVERIFY(!CollabService::isValidRelayUrl("https://trusted.example@evil.example"));
        QVERIFY(!CollabService::isValidRelayUrl("http://user:pass@127.0.0.1:8787"));

        // Rejet des flux HTTP non sécurisés et préférence AAC-LC (mp4a.40.2) sur HE-AAC (mp4a.40.5).
        const QByteArray mixedJson =
            "{\"playabilityStatus\":{\"status\":\"OK\"},"
            "\"videoDetails\":{\"title\":\"Sec\",\"author\":\"Art\",\"lengthSeconds\":\"180\"},"
            "\"streamingData\":{\"adaptiveFormats\":["
            "{\"itag\":140,\"mimeType\":\"audio/mp4; codecs=\\\"mp4a.40.2\\\"\",\"averageBitrate\":250000,\"url\":\"http://insecure.example/a.m4a\"},"
            "{\"itag\":139,\"mimeType\":\"audio/mp4; codecs=\\\"mp4a.40.5\\\"\",\"averageBitrate\":128000,\"url\":\"https://cdn.example/he.m4a\"},"
            "{\"itag\":140,\"mimeType\":\"audio/mp4; codecs=\\\"mp4a.40.2\\\"\",\"averageBitrate\":120000,\"url\":\"https://cdn.example/lc.m4a\"}"
            "]}}";
        const auto s = InnerTube::parsePlayerJson(mixedJson, "UA");
        QCOMPARE(s.url, QStringLiteral("https://cdn.example/lc.m4a"));

        const QByteArray httpHlsJson =
            "{\"playabilityStatus\":{\"status\":\"OK\"},"
            "\"videoDetails\":{\"title\":\"Live\",\"author\":\"Band\",\"lengthSeconds\":\"0\"},"
            "\"streamingData\":{\"hlsManifestUrl\":\"http://insecure.example/live.m3u8\"}}";
        QVERIFY(InnerTube::parsePlayerJson(httpHlsJson, "UA").url.isEmpty());
    }

    void downloaderStorageCleanup()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Paths paths;
        paths.data = dir.path();
        paths.library = dir.path() + "/library";
        paths.covers = dir.path() + "/covers";
        paths.bin = dir.path() + "/bin";
        paths.db = dir.path() + "/orpheus.db";
        QVERIFY(QDir().mkpath(paths.library));
        QVERIFY(QDir().mkpath(paths.covers));
        QVERIFY(QDir().mkpath(paths.bin));

        auto writeFile = [](const QString &path, int bytes) {
            QFile f(path);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(QByteArray(bytes, 'x'));
            f.close();
        };

        Database db;
        QString err;
        QVERIFY(db.open(paths.db, &err));
        YtDlp yt(paths.bin);
        Downloader dl(&db, &yt, paths);

        const qint64 pid = db.createPlaylist("Pinned", "user");
        Track valid = db.upsertTrack(input("vvvvvvvvvvv", "Valid", "Track"));
        const QString validPath = paths.library + "/vvvvvvvvvvv.m4a";
        const QString validCover = paths.covers + "/vvvvvvvvvvv.jpg";
        writeFile(validPath, 8192);
        writeFile(validCover, 2048);
        db.setFile(valid.id, validPath, "aac", 128, 8192, 180);
        db.addToPlaylist(pid, valid.id);

        const QString partPath = paths.library + "/stale123456.m4a.part";
        const QString orphanAudio = paths.library + "/orphan12345.m4a";
        const QString orphanCover = paths.covers + "/orphan12345.jpg";
        writeFile(partPath, 4096);
        writeFile(orphanAudio, 6144);
        writeFile(orphanCover, 1024);

        const auto before = dl.storageStats();
        QCOMPARE(before.audioCount, 1);
        QCOMPARE(before.orphanCount, 3);
        QCOMPARE(before.orphanBytes, qint64(4096 + 6144 + 1024));

        const auto report = dl.cleanupStorage(false);
        QCOMPARE(report.removedFiles, 3);
        QVERIFY(QFileInfo::exists(validPath));
        QVERIFY(QFileInfo::exists(validCover));
        QVERIFY(!QFileInfo::exists(partPath));
        QVERIFY(!QFileInfo::exists(orphanAudio));
        QVERIFY(!QFileInfo::exists(orphanCover));
    }

    void trackModelCachedCoversAndMarks()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Paths paths;
        paths.data = dir.path();
        paths.covers = dir.path() + "/covers";
        QVERIFY(QDir().mkpath(paths.covers));

        TrackModel model(&paths);
        Track t1 = input("aaaaaaaaaaa", "Daft Punk", "One More Time");
        t1.id = 1;
        Track t2 = input("bbbbbbbbbbb", "Daft Punk", "One More Time (Official Video)");
        t2.id = 2;
        model.setTracks({t1, t2});

        // Sans pochette locale, CoverRole pointe vers la miniature distante YouTube.
        QVERIFY(model.data(model.index(0), TrackModel::CoverRole).toString().startsWith(QLatin1String("https://")));
        QCOMPARE(model.data(model.index(0), TrackModel::InPlaylistRole).toString(), QString());

        // Marques "same" et "similar" via les clés précalculées.
        model.setMarks({1}, {matchKey("Daft Punk", "One More Time")});
        QCOMPARE(model.data(model.index(0), TrackModel::InPlaylistRole).toString(), QStringLiteral("same"));
        QCOMPARE(model.data(model.index(1), TrackModel::InPlaylistRole).toString(), QStringLiteral("similar"));

        // Pochette locale créée + updateTrack() rafraîchit le cache de pochette.
        const QString localCover = paths.coverFile("aaaaaaaaaaa");
        QFile f(localCover);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("jpg");
        f.close();
        model.updateTrack(t1);
        QVERIFY(model.data(model.index(0), TrackModel::CoverRole).toString().startsWith(QLatin1String("file://")));
    }

    void spotifySessionPersistenceCheckpoint()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString dbPath = dir.path() + "/session.db";

        {
            Database db;
            QString err;
            QVERIFY2(db.open(dbPath, &err), qPrintable(err));
            db.setSetting("spotify_sp_dc", "AQB_test_cookie_value");
            db.setSetting("spotify_sp_dc_source", "Orpheus");
            db.setSetting("spotify_access", "acc_123");
            db.setSetting("spotify_refresh", "ref_456");
            db.setSetting("spotify_expires", "9999999999");
            db.setSetting("spotify_user", "Tristan");
            db.checkpoint();
        }
        QSqlDatabase::removeDatabase("orpheus");

        {
            Database db;
            QString err;
            QVERIFY2(db.open(dbPath, &err), qPrintable(err));
            QCOMPARE(db.setting("spotify_sp_dc"), QStringLiteral("AQB_test_cookie_value"));
            QCOMPARE(db.setting("spotify_sp_dc_source"), QStringLiteral("Orpheus"));
            QCOMPARE(db.setting("spotify_access"), QStringLiteral("acc_123"));
            QCOMPARE(db.setting("spotify_refresh"), QStringLiteral("ref_456"));
            QCOMPARE(db.setting("spotify_expires"), QStringLiteral("9999999999"));
            QCOMPARE(db.setting("spotify_user"), QStringLiteral("Tristan"));
            db.removeSetting("spotify_sp_dc");
            db.checkpoint();
        }
        QSqlDatabase::removeDatabase("orpheus");

        {
            Database db;
            QString err;
            QVERIFY2(db.open(dbPath, &err), qPrintable(err));
            QCOMPARE(db.setting("spotify_sp_dc"), QString());
        }
    }

    void spotifyWebSearchParsing()
    {
        const QJsonObject apiJson = json(
            "{'tracks':{'items':["
            "{'id':'sp123','name':'Macarena','duration_ms':207000,'is_local':false,"
            "'artists':[{'name':'Damso'}],"
            "'album':{'name':'Lithopedion','images':[{'url':'https://i.scdn.co/300','width':300}]}}"
            "]}}");
        const auto apiTracks = parseSpotifyApiSearchTracks(apiJson);
        QCOMPARE(apiTracks.size(), 1);
        QCOMPARE(apiTracks[0].title, QStringLiteral("Macarena"));
        QCOMPARE(apiTracks[0].artist, QStringLiteral("Damso"));
        QCOMPARE(apiTracks[0].album, QStringLiteral("Lithopedion"));
        QCOMPARE(apiTracks[0].spotifyId, QStringLiteral("sp123"));
        QCOMPARE(apiTracks[0].thumbnail, QStringLiteral("https://i.scdn.co/300"));
        QVERIFY(qAbs(apiTracks[0].duration - 207.0) < 0.01);

        const QJsonObject pfJson = json(
            "{'searchV2':{'tracksV2':{'items':["
            "{'item':{'data':{'__typename':'Track','uri':'spotify:track:abc999','name':'Ipséité',"
            "'duration':{'totalMilliseconds':180000},"
            "'artists':{'items':[{'profile':{'name':'Damso'}}]},"
            "'albumOfTrack':{'name':'Ipséité','coverArt':{'sources':[{'url':'https://i.scdn.co/pf300','width':300}]}}}}}"
            "]}}}");
        const auto pfTracks = pathfinderSearchTracks(pfJson);
        QCOMPARE(pfTracks.size(), 1);
        QCOMPARE(pfTracks[0].title, QStringLiteral("Ipséité"));
        QCOMPARE(pfTracks[0].artist, QStringLiteral("Damso"));
        QCOMPARE(pfTracks[0].spotifyId, QStringLiteral("abc999"));
        QCOMPARE(pfTracks[0].thumbnail, QStringLiteral("https://i.scdn.co/pf300"));
    }

    void localStreamProxyForwardsUserAgentAndRange()
    {
        const QByteArray payload("0123456789ABCDEF");
        QTcpServer upstream;
        QVERIFY(upstream.listen(QHostAddress::LocalHost, 0));
        QByteArray seenUa;
        QByteArray seenRange;
        connect(&upstream, &QTcpServer::newConnection, &upstream, [&] {
            while (QTcpSocket *s = upstream.nextPendingConnection()) {
                connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
                auto buf = std::make_shared<QByteArray>();
                connect(s, &QTcpSocket::readyRead, s, [s, buf, &payload, &seenUa, &seenRange] {
                    buf->append(s->readAll());
                    if (!buf->contains("\r\n\r\n"))
                        return;
                    for (const QByteArray &line : buf->split('\n')) {
                        const QByteArray low = line.trimmed().toLower();
                        if (low.startsWith("user-agent:"))
                            seenUa = line.trimmed().mid(11).trimmed();
                        else if (low.startsWith("range:"))
                            seenRange = line.trimmed().mid(6).trimmed();
                    }
                    if (seenUa != "OrpheusTestUA/1.0") {
                        s->write("HTTP/1.1 403 Forbidden\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
                        s->disconnectFromHost();
                        return;
                    }
                    if (seenRange == "bytes=0-4") {
                        const QByteArray slice = payload.mid(0, 5);
                        s->write("HTTP/1.1 206 Partial Content\r\nContent-Type: audio/mp4\r\n"
                                 "Content-Range: bytes 0-4/16\r\nContent-Length: 5\r\nConnection: close\r\n\r\n"
                                 + slice);
                    } else {
                        s->write("HTTP/1.1 200 OK\r\nContent-Type: audio/mp4\r\nContent-Length: 16\r\n"
                                 "Connection: close\r\n\r\n" + payload);
                    }
                    s->disconnectFromHost();
                });
            }
        });

        LocalStreamProxy proxy;
        const QUrl remote(QStringLiteral("http://127.0.0.1:%1/audio.m4a").arg(upstream.serverPort()));
        const QUrl proxied = proxy.registerStream(remote, QStringLiteral("OrpheusTestUA/1.0"));
        QVERIFY(proxied.isValid());

        auto doRequest = [](quint16 port, const QByteArray &raw) {
            QTcpSocket client;
            QByteArray resp;
            QEventLoop loop;
            QTimer::singleShot(3000, &loop, &QEventLoop::quit);
            QObject::connect(&client, &QTcpSocket::connected, &client, [&] { client.write(raw); });
            QObject::connect(&client, &QTcpSocket::readyRead, &client, [&] { resp += client.readAll(); });
            QObject::connect(&client, &QTcpSocket::disconnected, &loop, &QEventLoop::quit);
            QObject::connect(&client, &QTcpSocket::errorOccurred, &loop, &QEventLoop::quit);
            client.connectToHost(QHostAddress::LocalHost, port);
            loop.exec();
            resp += client.readAll();
            return resp;
        };

        const QByteArray response = doRequest(
            quint16(proxied.port()),
            "GET " + proxied.path().toUtf8() + " HTTP/1.1\r\nHost: 127.0.0.1\r\nRange: bytes=0-4\r\n\r\n");
        QVERIFY2(response.startsWith("HTTP/1.1 206"), response.constData());
        QVERIFY2(response.endsWith("01234"), response.constData());
        QCOMPARE(seenUa, QByteArray("OrpheusTestUA/1.0"));
        QCOMPARE(seenRange, QByteArray("bytes=0-4"));

        const QByteArray badResp = doRequest(
            quint16(proxied.port()),
            "GET /s/doesnotexist HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n");
        QVERIFY2(badResp.startsWith("HTTP/1.1 404"), badResp.constData());
    }

    void localStreamProxyHandlesHeadAndRedirects()
    {
        const QByteArray payload("0123456789");
        QTcpServer upstream;
        QVERIFY(upstream.listen(QHostAddress::LocalHost, 0));
        const quint16 upPort = upstream.serverPort();
        connect(&upstream, &QTcpServer::newConnection, &upstream, [&upstream, &payload, upPort] {
            while (QTcpSocket *s = upstream.nextPendingConnection()) {
                connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
                auto buf = std::make_shared<QByteArray>();
                connect(s, &QTcpSocket::readyRead, s, [s, buf, &payload, upPort] {
                    buf->append(s->readAll());
                    const qsizetype hdrEnd = buf->indexOf("\r\n\r\n");
                    if (hdrEnd < 0)
                        return;
                    const QList<QByteArray> lines = buf->left(hdrEnd).split('\n');
                    const QList<QByteArray> reqLine = lines.first().trimmed().split(' ');
                    const QByteArray method = reqLine.value(0).toUpper();
                    const QByteArray path = reqLine.value(1);
                    QByteArray range;
                    for (int i = 1; i < lines.size(); ++i) {
                        const QByteArray l = lines[i].trimmed();
                        if (l.toLower().startsWith("range:"))
                            range = l.mid(6).trimmed();
                    }
                    // Comme googlevideo.com : HEAD est refusé en 403.
                    if (method == "HEAD") {
                        s->write("HTTP/1.1 403 Forbidden\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
                    } else if (path == "/redir") {
                        const QByteArray loc = "http://127.0.0.1:" + QByteArray::number(upPort) + "/audio";
                        s->write("HTTP/1.1 302 Found\r\nLocation: " + loc + "\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
                    } else if (path == "/audio" && range == "bytes=0-0") {
                        s->write("HTTP/1.1 206 Partial Content\r\nContent-Type: audio/mp4\r\n"
                                 "Content-Range: bytes 0-0/10\r\nContent-Length: 1\r\nConnection: close\r\n\r\n0");
                    } else if (path == "/audio") {
                        s->write("HTTP/1.1 200 OK\r\nContent-Type: audio/mp4\r\nContent-Length: 10\r\n"
                                 "Connection: close\r\n\r\n" + payload);
                    } else {
                        s->write("HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
                    }
                    s->disconnectFromHost();
                });
            }
        });

        LocalStreamProxy proxy;
        const QUrl redirUrl(QStringLiteral("http://127.0.0.1:%1/redir").arg(upPort));
        const QUrl proxied = proxy.registerStream(redirUrl, QStringLiteral("OrpheusTestUA/2.0"));
        QVERIFY(proxied.isValid());

        auto doRequest = [](quint16 port, const QByteArray &raw) {
            QTcpSocket client;
            QByteArray resp;
            QEventLoop loop;
            QTimer::singleShot(3000, &loop, &QEventLoop::quit);
            QObject::connect(&client, &QTcpSocket::connected, &client, [&] { client.write(raw); });
            QObject::connect(&client, &QTcpSocket::readyRead, &client, [&] { resp += client.readAll(); });
            QObject::connect(&client, &QTcpSocket::disconnected, &loop, &QEventLoop::quit);
            QObject::connect(&client, &QTcpSocket::errorOccurred, &loop, &QEventLoop::quit);
            client.connectToHost(QHostAddress::LocalHost, port);
            loop.exec();
            resp += client.readAll();
            return resp;
        };

        const QByteArray headResp = doRequest(
            quint16(proxied.port()),
            "HEAD " + proxied.path().toUtf8() + " HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n");
        QVERIFY2(headResp.startsWith("HTTP/1.1 200 OK\r\n"), headResp.constData());
        QVERIFY2(headResp.contains("Content-Length: 10\r\n"), headResp.constData());
        QVERIFY2(!headResp.contains("302"), headResp.constData());

        const QByteArray getResp = doRequest(
            quint16(proxied.port()),
            "GET " + proxied.path().toUtf8() + " HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n");
        QVERIFY2(getResp.startsWith("HTTP/1.1 200 OK\r\n"), getResp.constData());
        QVERIFY2(!getResp.contains("302 OK"), getResp.constData());
        QVERIFY2(getResp.endsWith(payload), getResp.constData());
    }

    void spotifySearchChunkDiscoveryAndParsing()
    {
        const QString fakeMainJs = QStringLiteral(
            "var a={2706:\"xpui-routes-recent-searches\",4406:\"xpui-routes-search\"};"
            "var b={4406:\"57c7d794\",14406:\"deadbeef\",2706:\"ecf04ab9\"};"
            "var c={4406:\"3b73b3ec\",4406:\"57c7d794\"};");
        const QUrl mainUrl(QStringLiteral("https://open.spotifycdn.com/cdn/build/web-player/web-player.0605686e.js"));
        const QList<QUrl> urls = spotifySearchChunkUrls(fakeMainJs, mainUrl);
        QCOMPARE(urls.size(), 2);
        QCOMPARE(urls[0], QUrl(QStringLiteral("https://open.spotifycdn.com/cdn/build/web-player/xpui-routes-search.57c7d794.js")));
        QCOMPARE(urls[1], QUrl(QStringLiteral("https://open.spotifycdn.com/cdn/build/web-player/xpui-routes-search.3b73b3ec.js")));

        const QJsonObject liveShape = json(
            "{'searchV2':{'tracksV2':{'items':["
            "{'item':{'data':{'__typename':'Track','uri':'spotify:track:2ewjMyCbNv2X1dB2qIDCwD',"
            "'name':'Macarena','duration':{'totalMilliseconds':206840},"
            "'artists':{'items':[{'profile':{'name':'Damso'}}]},"
            "'albumOfTrack':{'name':'Ipséité','coverArt':{'sources':[{'url':'https://i.scdn.co/mac','width':300}]}}}}}"
            "]}}}");
        const QList<Track> parsed = pathfinderSearchTracks(liveShape);
        QCOMPARE(parsed.size(), 1);
        QCOMPARE(parsed[0].spotifyId, QStringLiteral("2ewjMyCbNv2X1dB2qIDCwD"));
        QCOMPARE(parsed[0].title, QStringLiteral("Macarena"));
        QCOMPARE(parsed[0].artist, QStringLiteral("Damso"));
        QVERIFY(qAbs(parsed[0].duration - 206.84) < 0.01);
    }

    void innerTubeContentLengthParsing()
    {
        const QByteArray playerPayload =
            "{\"playabilityStatus\":{\"status\":\"OK\"},"
            "\"videoDetails\":{\"title\":\"Damso - Macarena\",\"author\":\"Damso\",\"lengthSeconds\":\"207\"},"
            "\"streamingData\":{\"adaptiveFormats\":["
            "{\"itag\":139,\"mimeType\":\"audio/mp4; codecs=\\\"mp4a.40.5\\\"\",\"bitrate\":50156,\"contentLength\":\"1316741\",\"url\":\"https://rr1.googlevideo.com/a139\"},"
            "{\"itag\":140,\"mimeType\":\"audio/mp4; codecs=\\\"mp4a.40.2\\\"\",\"bitrate\":130885,\"contentLength\":\"3492632\",\"url\":\"https://rr1.googlevideo.com/a140\"}"
            "]}}";
        const InnerTube::AudioStream s = InnerTube::parsePlayerJson(playerPayload, QStringLiteral("TestUA/1.0"));
        QCOMPARE(s.url, QStringLiteral("https://rr1.googlevideo.com/a140"));
        QCOMPARE(s.codec, QStringLiteral("aac"));
        QCOMPARE(s.ext, QStringLiteral("m4a"));
        QCOMPARE(s.contentLength, qint64(3492632));
        QVERIFY(s.error.isEmpty());
    }

    void spotifyCatalogArtistAndAlbumParsing()
    {
        const QJsonObject searchData = json(
            "{'searchV2':{"
            "'tracksV2':{'items':[{'item':{'data':{'__typename':'Track','uri':'spotify:track:tr1','name':'Macarena',"
            "'duration':{'totalMilliseconds':206840},'artists':{'items':[{'profile':{'name':'Damso'}}]},"
            "'albumOfTrack':{'name':'Ipséité','coverArt':{'sources':[{'url':'https://i.scdn.co/t300','width':300}]}}}}}]},"
            "'artists':{'items':[{'data':{'uri':'spotify:artist:2UwqpfQtNuhBwviIC0f2ie','profile':{'name':'Damso'},"
            "'visuals':{'avatarImage':{'sources':[{'url':'https://i.scdn.co/a640','width':640},{'url':'https://i.scdn.co/a320','width':320}]}}}}]},"
            "'albumsV2':{'items':[{'data':{'uri':'spotify:album:4XepktwGE97ocSNsBFLpH5','name':'BĒYĀH',"
            "'artists':{'items':[{'profile':{'name':'Damso'},'uri':'spotify:artist:2UwqpfQtNuhBwviIC0f2ie'}]},"
            "'coverArt':{'sources':[{'url':'https://i.scdn.co/al300','width':300}]},'date':{'year':2025}}}]},"
            "'playlists':{'items':[{'data':{'uri':'spotify:playlist:pl1','name':'Best of Damso',"
            "'ownerV2':{'data':{'name':'Spotify'}},'images':{'items':[{'sources':[{'url':'https://i.scdn.co/p300','width':300}]}]}}}]}"
            "}}");
        const SpotifySearchCatalog cat = pathfinderSearchCatalog(searchData);
        QCOMPARE(cat.tracks.size(), 1);
        QCOMPARE(cat.artists.size(), 1);
        QCOMPARE(cat.artists[0].id, QStringLiteral("2UwqpfQtNuhBwviIC0f2ie"));
        QCOMPARE(cat.artists[0].name, QStringLiteral("Damso"));
        QCOMPARE(cat.artists[0].image, QStringLiteral("https://i.scdn.co/a320"));
        QCOMPARE(cat.albums.size(), 1);
        QCOMPARE(cat.albums[0].id, QStringLiteral("4XepktwGE97ocSNsBFLpH5"));
        QCOMPARE(cat.albums[0].artistId, QStringLiteral("2UwqpfQtNuhBwviIC0f2ie"));
        QCOMPARE(cat.albums[0].year, QStringLiteral("2025"));
        QCOMPARE(cat.playlists.size(), 1);
        QCOMPARE(cat.playlists[0].owner, QStringLiteral("Spotify"));

        const QJsonObject artistData = json(
            "{'artistUnion':{'uri':'spotify:artist:2UwqpfQtNuhBwviIC0f2ie','profile':{'name':'Damso'},"
            "'visuals':{'avatarImage':{'sources':[{'url':'https://i.scdn.co/ov640','width':640}]}},"
            "'stats':{'monthlyListeners':6232012},"
            "'discography':{"
            "'topTracks':{'items':[{'track':{'uri':'spotify:track:top1','name':'Impardonnable',"
            "'duration':{'totalMilliseconds':190373},'artists':{'items':[{'profile':{'name':'Damso'}}]},"
            "'albumOfTrack':{'name':'BĒYĀH','coverArt':{'sources':[{'url':'https://i.scdn.co/ovt300','width':300}]}}}}]},"
            "'albums':{'items':[{'releases':{'items':[{'uri':'spotify:album:alb1','name':'BĒYĀH',"
            "'date':{'year':2025},'type':'ALBUM','tracks':{'totalCount':18},"
            "'coverArt':{'sources':[{'url':'https://i.scdn.co/ova300','width':300}]}}]}}]},"
            "'singles':{'items':[{'releases':{'items':[{'uri':'spotify:album:sg1','name':'Single Test',"
            "'date':{'year':2024},'type':'SINGLE','tracks':{'totalCount':1},"
            "'coverArt':{'sources':[{'url':'https://i.scdn.co/ovs300','width':300}]}}]}}]}"
            "}}}");
        const SpotifyArtistOverview ov = pathfinderArtistOverview(artistData);
        QCOMPARE(ov.name, QStringLiteral("Damso"));
        QCOMPARE(ov.monthlyListeners, qint64(6232012));
        QCOMPARE(ov.topTracks.size(), 1);
        QCOMPARE(ov.topTracks[0].spotifyId, QStringLiteral("top1"));
        QCOMPARE(ov.topTracks[0].title, QStringLiteral("Impardonnable"));
        QCOMPARE(ov.albums.size(), 1);
        QCOMPARE(ov.albums[0].trackCount, 18);
        QCOMPARE(ov.singles.size(), 1);
        QCOMPARE(ov.singles[0].kind, QStringLiteral("Single"));

        const QJsonObject albumData = json(
            "{'albumUnion':{'uri':'spotify:album:4XepktwGE97ocSNsBFLpH5','name':'BĒYĀH','type':'ALBUM',"
            "'date':{'isoString':'2025-10-01T00:00:00Z'},"
            "'artists':{'items':[{'uri':'spotify:artist:2UwqpfQtNuhBwviIC0f2ie','profile':{'name':'Damso'}}]},"
            "'coverArt':{'sources':[{'url':'https://i.scdn.co/det300','width':300}]},"
            "'tracksV2':{'items':[{'track':{'uri':'spotify:track:at1','name':'Impardonnable',"
            "'duration':{'totalMilliseconds':190373},'artists':{'items':[{'profile':{'name':'Damso'}}]}}}]}"
            "}}");
        const SpotifyAlbumDetail det = pathfinderAlbumDetail(albumData);
        QCOMPARE(det.id, QStringLiteral("4XepktwGE97ocSNsBFLpH5"));
        QCOMPARE(det.artistId, QStringLiteral("2UwqpfQtNuhBwviIC0f2ie"));
        QCOMPARE(det.year, QStringLiteral("2025"));
        QCOMPARE(det.tracks.size(), 1);
        QCOMPARE(det.tracks[0].album, QStringLiteral("BĒYĀH"));
        QCOMPARE(det.tracks[0].thumbnail, QStringLiteral("https://i.scdn.co/det300"));
    }

    void innerTubeChunkedRangeDownload()
    {
        constexpr qint64 kTotalSize = 4718592;  // 4.5 Mio -> 5 blocs Range (teste aussi la relève au-delà de 4 workers)
        constexpr qint64 kMaxChunk = 1024 * 1024;
        QByteArray expected;
        expected.resize(int(kTotalSize));
        for (int i = 0; i < expected.size(); ++i)
            expected[i] = char((i * 31 + 17) & 0xFF);

        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        const quint16 port = server.serverPort();

        QList<QPair<qint64, qint64>> requestedRanges;
        bool failedSecondChunkOnce = false;
        bool oversizedChunk = false;

        QObject::connect(&server, &QTcpServer::newConnection, &server, [&] {
            while (QTcpSocket *sock = server.nextPendingConnection()) {
                auto buf = std::make_shared<QByteArray>();
                QObject::connect(sock, &QTcpSocket::readyRead, sock, [&, sock, buf] {
                    buf->append(sock->readAll());
                    const qsizetype hdrEnd = buf->indexOf("\r\n\r\n");
                    if (hdrEnd < 0)
                        return;
                    const QByteArray header = buf->left(hdrEnd);
                    buf->remove(0, hdrEnd + 4);
                    const QList<QByteArray> lines = header.split('\n');
                    if (lines.isEmpty()) {
                        sock->disconnectFromHost();
                        return;
                    }
                    const QByteArray reqLine = lines.first().trimmed();
                    const QByteArray path = reqLine.split(' ').value(1);

                    if (path == "/forbidden.m4a") {
                        sock->write("HTTP/1.1 403 Forbidden\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
                        sock->disconnectFromHost();
                        return;
                    }

                    qint64 start = 0;
                    qint64 end = kTotalSize - 1;
                    bool hasRange = false;
                    for (const QByteArray &raw : lines) {
                        const QByteArray line = raw.trimmed();
                        if (line.toLower().startsWith("range: bytes=")) {
                            const QByteArray spec = line.mid(13);
                            const qsizetype dash = spec.indexOf('-');
                            if (dash > 0) {
                                start = spec.left(dash).toLongLong();
                                end = spec.mid(dash + 1).toLongLong();
                                hasRange = true;
                            }
                        }
                    }
                    if (!hasRange || start < 0 || end < start || end >= kTotalSize) {
                        sock->write("HTTP/1.1 416 Range Not Satisfiable\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
                        sock->disconnectFromHost();
                        return;
                    }
                    const qint64 len = end - start + 1;
                    requestedRanges.append(qMakePair(start, end));
                    if (len > kMaxChunk)
                        oversizedChunk = true;

                    // Simule une erreur transitoire 503 sur le 2e bloc une fois pour tester le réessai.
                    if (start == kMaxChunk && !failedSecondChunkOnce) {
                        failedSecondChunkOnce = true;
                        sock->write("HTTP/1.1 503 Service Unavailable\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
                        sock->disconnectFromHost();
                        return;
                    }

                    const QByteArray resp =
                        "HTTP/1.1 206 Partial Content\r\n"
                        "Accept-Ranges: bytes\r\n"
                        "Content-Type: audio/mp4\r\n"
                        "Content-Range: bytes "
                        + QByteArray::number(start) + "-" + QByteArray::number(end) + "/"
                        + QByteArray::number(kTotalSize) + "\r\n"
                        "Content-Length: "
                        + QByteArray::number(len) + "\r\n"
                        "Connection: close\r\n\r\n";
                    sock->write(resp);
                    sock->write(expected.constData() + start, len);
                    sock->disconnectFromHost();
                });
                QObject::connect(sock, &QTcpSocket::disconnected, sock, &QObject::deleteLater);
            }
        });

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        InnerTube it;

        // 1) Téléchargement réussi en 5 blocs parallèles (4 workers) + 1 réessai après 503.
        const QString okPart = dir.filePath("track.m4a.part");
        bool gotOk = false;
        int gotStatus = 0;
        QString gotErr;
        double maxProgress = 0;
        QEventLoop loop;
        QTimer::singleShot(15000, &loop, &QEventLoop::quit);
        it.downloadRangeFile(
            QUrl(QStringLiteral("http://127.0.0.1:%1/audio.m4a").arg(port)),
            QStringLiteral("OrpheusTest/1.0"), kTotalSize, okPart,
            [&](double pct) { maxProgress = qMax(maxProgress, pct); },
            [&](bool ok, int httpStatus, const QString &err) {
                gotOk = ok;
                gotStatus = httpStatus;
                gotErr = err;
                loop.quit();
            });
        loop.exec();

        QVERIFY2(gotOk, qPrintable(gotErr));
        QCOMPARE(gotStatus, 206);
        QVERIFY(failedSecondChunkOnce);
        QVERIFY(!oversizedChunk);
        QCOMPARE(requestedRanges.size(), 6);
        QVERIFY(maxProgress >= 99.9);
        QFile f(okPart);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray actual = f.readAll();
        f.close();
        QCOMPARE(actual.size(), expected.size());
        QCOMPARE(actual, expected);

        // 2) Échec 403 : pas de boucle de réessai, fichier .part supprimé proprement.
        const QString badPart = dir.filePath("forbidden.m4a.part");
        bool badOk = true;
        int badStatus = 0;
        QEventLoop loop2;
        QTimer::singleShot(15000, &loop2, &QEventLoop::quit);
        it.downloadRangeFile(
            QUrl(QStringLiteral("http://127.0.0.1:%1/forbidden.m4a").arg(port)),
            QStringLiteral("OrpheusTest/1.0"), kTotalSize, badPart,
            [](double) {},
            [&](bool ok, int httpStatus, const QString &) {
                badOk = ok;
                badStatus = httpStatus;
                loop2.quit();
            });
        loop2.exec();

        QVERIFY(!badOk);
        QCOMPARE(badStatus, 403);
        QVERIFY(!QFileInfo::exists(badPart));
    }
};

QTEST_GUILESS_MAIN(CoreTest)
#include "tst_core.moc"
