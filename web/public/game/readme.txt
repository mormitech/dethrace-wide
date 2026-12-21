GAME DATA GOES HERE
===================

This folder is where the web version of Carmageddon looks for the game's files.
The files are copyrighted and are NOT part of the project, so they are not
deployed with it. You copy them here by hand, once:

1. Take your own copy of Carmageddon (the folder that contains CARMA.EXE and DATA).
2. Copy the DATA folder into this folder, so that this exists:

       game/DATA/...      (for example game/DATA/GENERAL.TXT, game/DATA/RACES.TXT)

   Only the DATA folder is needed, nothing else from the game folder.
3. Keep the file and folder names exactly as they are in the original (upper case).
   Servers are case sensitive.
4. The page needs a list of the files. The deploy creates it as game-manifest.json
   next to index.html when game/DATA exists, so run the deploy again after
   copying (GitHub: Actions -> "Deploy web" -> Run workflow). By hand it is:

       node tools/manifest.mjs <site folder>

   (see "Hosting it on your own web server" in the project README).
5. Open the site. The first start downloads about 210 MB.

Deploys replace the site but never touch this folder, apart from this readme.txt.
Do not publish the game files to the public: only serve them to people who own the game.
