// The pictures of screenshot_max.

static Image Shrink( const Image &big, int scale )
{
	Image small;
	small.w = big.w / scale;
	small.h = big.h / scale;
	small.rgb.resize( small.w * small.h * 3 );
	for ( int y = 0; y < small.h; y++ )
		for ( int x = 0; x < small.w; x++ )
			for ( int k = 0; k < 3; k++ ) {
				int sum = 0;
				for ( int j = 0; j < scale * scale; j++ )
					sum += big.at( x * scale + j % scale, y * scale + j / scale, k );
				small.rgb[( y * small.w + x ) * 3 + k] = sum / ( scale * scale );
			}
	return small;
}

// how far the picture is from itself moved by one pixel: large when it is offset
static double Offset( const Image &a, const Image &b, int dx, int dy )
{
	double sum = 0;
	for ( int y = 8; y < a.h - 8; y++ )
		for ( int x = 8; x < a.w - 8; x++ )
			sum += abs( a.gray( x, y ) - b.gray( x + dx, y + dy ) );
	return sum / ( a.w * a.h );
}

// Jagged edges go from one side to the other in one step. Counts the pixels in between,
// along the left edge of the back wall.
static double InBetween( const Image &image )
{
	int between = 0, rows = 0;
	for ( int y = image.h / 20; y < image.h * 2 / 5; y++ ) {
		const int dark = image.gray( image.w / 8, y ), light = image.gray( 2, y );
		rows++;
		for ( int x = 0; x < image.w / 8; x++ ) {
			const int g = image.gray( x, y );
			if ( g > dark + 25 && g < light - 12 ) {
				between++;
				break;
			}
		}
	}
	return (double)between / rows;
}

static Image Take( const char *name, const std::vector<Sprite> &sprites, const char *scale, const char *with = "screenshot_max" )
{
	SetCvar( "r_maxShotScale", scale );
	command = with;
	const Image image = Draw( name, sprites );
	command = "screenshot_tga";
	return image;
}

static void MaxScreenshots()
{
	std::vector<Sprite> things = {
		{ "smoke", { 200, 0, 10 }, 40, { 255, 255, 255, 200 }, 0, RT_SPRITE },
		{ "flash", { 398, 60, 120 }, 24, { 255, 255, 255, 255 }, 0, RT_SPRITE },
		{ "bolt", { 250, -60, 60 }, 3, { 255, 255, 255, 255 }, 0, RT_ELECTRICITY } };
	hud = true;
	const Image plain = Draw( "plain", things );
	Check( plain.gray( 530, 410 ) > 200, "the screen has something flat on it" );
	const int lod = cvars["r_lodbias"].modificationCount;

	const Image twice = Take( "max-2x", things, "0" );
	Check( twice.w == width * 2 && twice.h == height * 2, "a small screen gives a picture twice its size" );
	const Image shrunk = Shrink( twice, 2 );
	const double here = Offset( shrunk, plain, 0, 0 );
	printf( "       difference from an ordinary screenshot: %.2f\n", here );
	Check( here < 2.5, "it shows the same as an ordinary screenshot" );
	Check( here < Offset( shrunk, plain, 1, 0 ) && here < Offset( shrunk, plain, -1, 0 ) && here < Offset( shrunk, plain, 0, 1 )
		&& here < Offset( shrunk, plain, 0, -1 ), "in the same place" );
	printf( "       smooth pixels along an edge: %.2f, %.2f before\n", InBetween( twice ), InBetween( plain ) );
	Check( InBetween( twice ) > 0.6 && InBetween( twice ) > InBetween( plain ) * 1.3, "edges are smooth" );

	const Image once = Take( "max-1x", things, "1" );
	Check( once.w == width && InBetween( once ) > 0.6, "a picture the size of the screen is smooth too" );
	const double sizes = Difference( once, shrunk );
	printf( "       the two sizes differ by %.2f\n", sizes );
	Check( sizes < 1.5, "and shows the same as the larger one" );
	const Image four = Take( "max-4x", things, "4" );
	Check( four.w == width * 4 && Difference( Shrink( four, 4 ), once ) < 2, "four times the screen works too" );

	// one bolt of lightning, and not one for each pass
	const std::vector<Sprite> bolt = { things[2] };
	hud = false;
	const Image empty = Draw( "empty", {} ), oneBolt = Draw( "bolt", bolt ), emptyMax = Take( "empty-max", {}, "1" );
	const Image maxBolt = Take( "bolt-max", bolt, "1" );
	int brightest = 0, lit = 0, litMax = 0;
	for ( int y = 0; y < height; y++ )
		for ( int x = 0; x < width; x++ ) {
			lit += abs( oneBolt.gray( x, y ) - empty.gray( x, y ) ) > 12;
			litMax += abs( maxBolt.gray( x, y ) - emptyMax.gray( x, y ) ) > 12;
			brightest = Q_max( brightest, maxBolt.gray( x, y ) - emptyMax.gray( x, y ) );
		}
	printf( "       lightning covers %d pixels, %d in an ordinary screenshot\n", litMax, lit );
	Check( lit > 50 && litMax < lit * 2 && brightest > 60, "lightning is one clear bolt" );

	hud = true;
	things.pop_back();		// every frame has another bolt
	const Image still = Draw( "still", things );
	Take( "still-max", things, "2" );
	Check( Difference( Draw( "after", things ), still ) == 0, "the game looks exactly as before afterwards" );
	Check( cvars["r_lodbias"].modificationCount == lod && cvars["r_lodscale"].integer == atoi( cvars["r_lodscale"].string ), "no setting was changed" );

	// motion blur belongs in the picture
	SetCvar( "r_motionBlur", "1" );
	turning = 3;
	const Image blurred = Draw( "turning", things ), blurredMax = Take( "turning-max", things, "1" );
	turning = 0;
	SetCvar( "r_motionBlur", "0" );
	const Image sharp = Take( "sharp-max", things, "1" );
	printf( "       turning view: %.2f from an ordinary one, %.2f from a still one\n", Difference( blurredMax, blurred ), Difference( blurredMax, sharp ) );
	Check( Difference( blurredMax, blurred ) < Difference( blurredMax, sharp ) * 0.6, "motion blur is in the picture" );

	// Photo Mode
	SetCvar( "st_photoMode", "1" );
	Check( Take( "photo", things, "2", "screenshot_png" ).w == width * 2, "Photo Mode takes the best picture" );
	SetCvar( "r_maxShotPhotoMode", "0" );
	Check( Take( "photo-off", things, "2", "screenshot_png" ).w == width, "unless that is switched off" );
	SetCvar( "st_photoMode", "0" );
	SetCvar( "r_maxShotPhotoMode", "1" );
	Check( Take( "png", things, "2", "screenshot_png" ).w == width, "an ordinary screenshot stays ordinary" );

	SetCvar( "cl_avidemo", "30" );
	command = "screenshot_max";
	picture.clear();
	Draw( "video", things );
	Check( picture.empty(), "not while a video is recorded" );
	SetCvar( "cl_avidemo", "0" );

	// a restart between the command and the frame
	commands["screenshot_max"]();
	re->Shutdown( qfalse, qtrue );
	Start();
	command = "screenshot_tga";
	Check( Difference( Draw( "restart", things ), still ) == 0, "a video restart in between does no harm" );
}
