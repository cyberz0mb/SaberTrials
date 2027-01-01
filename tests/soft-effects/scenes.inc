static void Effects( bool soft, bool light )
{
	SetCvar( "r_softSprites", soft ? "1" : "0" );
	SetCvar( "r_smokeLight", light ? "1" : "0" );
}

static Sprite Make( const char *shader, float x, float y, float z, float radius, int alpha = 255, int flags = 0, refEntityType_t type = RT_SPRITE )
{
	return { shader, { x, y, z }, radius, { 255, 255, 255, (byte)alpha }, flags, type };
}

// one picture with the effects off and one with soft edges
static std::array<Image, 2> Pair( const std::string &name, const std::vector<Sprite> &sprites, int flags = 0 )
{
	Effects( false, false );
	const Image off = Draw( ( name + "-off" ).c_str(), sprites, {}, flags );
	Effects( true, false );
	return { off, Draw( ( name + "-soft" ).c_str(), sprites, {}, flags ) };
}

static void Scenes()
{
	Effects( false, false );
	const Image empty = Draw( "empty", {} );
	Check( empty.w == width && empty.gray( width / 2, height / 2 ) > 20, "the room is drawn" );
	Effects( true, true );
	Check( Difference( Draw( "empty-on", {} ), empty ) == 0, "nothing to soften: the same picture" );

	const Sprite smoke = Make( "smoke", 200, 0, 10, 40, 200 );
	int x, y, wallX, wallY;
	Project( 200, 0, 0, &x, &y );
	const auto floor = Pair( "smoke", { smoke } );
	const int hard = HardestStep( floor[0], empty, x, y - 60, y + 60 ), softened = HardestStep( floor[1], empty, x, y - 60, y + 60 );
	printf( "       smoke on the floor: hardest step %d, soft %d\n", hard, softened );
	Check( hard > 100 && softened < hard / 6, "smoke no longer ends in a line on the floor" );
	Check( Strength( floor[1], empty ) > Strength( floor[0], empty ) * 0.7, "and most of it is still there" );

	const auto flash = Pair( "flash", { Make( "flash", 398, 60, 120, 24 ) } );
	const double kept = Strength( flash[1], empty ) / Strength( flash[0], empty );
	printf( "       flash on the wall: %.2f of its strength\n", kept );
	Check( kept > 0.7 && kept < 1.5, "a flash right on the wall stays bright" );

	const auto ring = Pair( "ring", { Make( "flash", 200, 40, 1, 50, 255, 0, RT_ORIENTED_QUAD ) } );
	const double ringKept = Strength( ring[1], empty ) / Strength( ring[0], empty );
	printf( "       ring on the floor: %.2f of its strength\n", ringKept );
	Check( ringKept > 0.9 && ringKept < 1.05, "a ring flat on the floor stays bright" );

	const auto air = Pair( "air", { Make( "smoke", 200, 60, 120, 30, 200 ) } );
	Check( Strength( air[0], empty ) > 10000 && Difference( air[1], air[0] ) < 0.05, "smoke in the air looks the same" );
	const auto sky = Pair( "sky", { Make( "smoke", 330, 262, 150, 40, 200 ) } );
	Check( Strength( sky[0], empty ) > 10000 && Difference( sky[1], sky[0] ) < 0.05, "and so does smoke in front of the sky" );
	const auto behind = Pair( "behind", { Make( "smoke", 425, 0, 60, 40, 200 ), Make( "flash", 418, 60, 60, 20 ) } );
	Check( Difference( behind[1], empty ) == 0, "nothing shows through a wall" );
	const auto front = Pair( "depthhack", { Make( "smoke", 200, 0, 10, 40, 200, RF_DEPTHHACK ) } );
	Check( Difference( front[1], front[0] ) == 0, "what is drawn over everything isn't touched" );
	const auto menu = Pair( "menu", { smoke }, RDF_NOWORLDMODEL );
	Check( Difference( menu[1], menu[0] ) == 0, "nor is a menu model's smoke" );
	const auto masked = Pair( "masked", { Make( "masked", 200, 0, 10, 40 ) } );
	Check( Strength( masked[0], empty ) > 10000 && Difference( masked[1], masked[0] ) == 0, "nor a solid picture" );

	const char *shaders[] = { "twoflash", "glowflash", "dark" };
	for ( const char *shader : shaders ) {
		const auto pair = Pair( shader, { Make( shader, 200, 0, 10, 40 ) } );
		const int before = HardestStep( pair[0], empty, x, y - 60, y + 60 ), after = HardestStep( pair[1], empty, x, y - 60, y + 60 );
		printf( "       %s: hardest step %d, soft %d\n", shader, before, after );
		Check( before > 20 && after < before / 2, ( std::string( shader ) + " is soft too" ).c_str() );
	}
	const auto fogged = Pair( "fog", { Make( "smoke", 330, -150, 8, 30, 200 ), Make( "flash", 398, -180, 100, 24 ) } );
	Project( 330, -150, 0, &wallX, &wallY );
	const int fogHard = HardestStep( fogged[0], empty, wallX, wallY - 50, wallY + 50 ), fogSoft = HardestStep( fogged[1], empty, wallX, wallY - 50, wallY + 50 );
	printf( "       in fog: hardest step %d, soft %d\n", fogHard, fogSoft );
	Check( fogHard > 60 && fogSoft < fogHard / 3, "smoke in fog is soft too" );

	// several effects, one after another and in one batch
	std::vector<Sprite> many;
	for ( int i = 0; i < 300; i++ )
		many.push_back( Make( i % 7 == 3 ? "flash" : i % 11 == 5 ? "masked" : "smoke", 120 + ( i * 37 ) % 260, ( i * 53 ) % 200 - 100, ( i * 17 ) % 50, 10 + i % 30, 60 ) );
	const auto crowd = Pair( "crowd", many );
	Check( Difference( crowd[1], empty ) > 1, "300 sprites at once" );

	std::vector<Sprite> sizes;
	for ( int i = 0; i < 5; i++ )
		sizes.push_back( Make( "smoke", 180, 150 - 70 * i, 4 + 4 * i, 12 + 12 * i, 200 ) );
	for ( int i = 0; i < 4; i++ )
		sizes.push_back( Make( "flash", 397, 180 - 90 * i, 150, 8 + 12 * i ) );
	Pair( "sizes", sizes );

	// light
	const Sprite puff = Make( "smoke", 200, 0, 60, 30, 200 );
	Project( puff.at[0], puff.at[1], puff.at[2], &x, &y );
	Effects( false, false );
	const Image plain = Draw( "light-off", { puff } );
	Effects( false, true );
	const Image room = Draw( "light-room", { puff } );
	Check( room.gray( x, y ) < plain.gray( x, y ) * 0.95 && room.gray( x, y ) > plain.gray( x, y ) * 0.45, "smoke in a dim room is darker, not black" );
	const Light red = { { 200, 45, 60 }, 150, { 1, 0.1f, 0.1f } };
	const Image lit = Draw( "light-red", { puff }, { red } );
	printf( "       smoke near a red light: %d %d %d, in the room %d %d %d\n", lit.at( x, y, 0 ), lit.at( x, y, 1 ), lit.at( x, y, 2 ),
		room.at( x, y, 0 ), room.at( x, y, 1 ), room.at( x, y, 2 ) );
	Check( lit.at( x, y, 0 ) > lit.at( x, y, 1 ) * 1.3, "smoke beside a red light turns red" );
	Check( lit.at( x - 25, y, 0 ) - lit.at( x - 25, y, 1 ) > lit.at( x + 25, y, 0 ) - lit.at( x + 25, y, 1 ), "more on the side of the light" );
	Effects( false, false );
	const Image fire = Draw( "fire-off", { Make( "flash", 200, 0, 60, 30 ) }, { red } );
	Effects( false, true );
	Check( Difference( fire, Draw( "fire-lit", { Make( "flash", 200, 0, 60, 30 ) }, { red } ) ) == 0, "fire makes its own light and stays as it was" );

	// together with motion blur, then everything off again
	SetCvar( "r_motionBlur", "1" );
	Effects( true, true );
	const Image blur = Draw( "blur", { smoke } );
	SetCvar( "r_motionBlur", "0" );
	Check( Difference( blur, Draw( "blur-off", { smoke } ) ) < 0.5, "works together with motion blur" );
	Effects( false, false );
	Check( Difference( Draw( "again-off", { smoke } ), floor[0] ) == 0, "switched off: exactly as before" );

	// a video restart in the middle of it
	Effects( true, false );
	re->Shutdown( qfalse, qtrue );
	Start();
	Check( Difference( Draw( "restart", { smoke } ), floor[1] ) == 0, "still there after a video restart" );
}
