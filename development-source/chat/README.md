# Match chat integration

[Match chat](../../docs/Match-chat.txt) describes the player controls, channel access and account linking. The game channels work independently of Discord.

The Windows direct-message adapter uses the C++ Discord Social SDK. Obtain the SDK from the Discord Developer Portal for your application. Set the CMake cache path `DISCORD_SOCIAL_SDK` to the directory containing its `include` and Windows `lib` directories. Build the adapter with CMake and place the adapter and the corresponding Discord runtime alongside the game client. Read the SDK terms and notices supplied with your download.

The account service exchanges the authorization code for the signed-in player. Use matching application settings in the adapter and account service when building for your own application. Clan chat uses a verified account and a server-managed roster. The Discord application ID identifies the application publicly. The OAuth client secret belongs in the account service environment.
