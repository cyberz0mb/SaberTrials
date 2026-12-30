// Stock Jedi Academy title art was authored for a 4:3 viewport, even though
// the texture is square. The optional splash_16_9 has its own composition.
struct STSplashRect { int x, y, w, h; };
static STSplashRect ST_SplashFit(int width, int height, bool wideArt) {
    const int num = wideArt ? 16 : 4;
    const int den = wideArt ? 9 : 3;
    int w = width, h = height;
    if (width * den > height * num) w = height * num / den;
    else h = width * den / num;
    return {(width-w)/2, (height-h)/2, w, h};
}
template<typename Loader>
static auto ST_SplashImage(int width, int height, Loader load, STSplashRect& rect) -> decltype(load("")) {
    auto image = width * 2 >= height * 3 ? load("menu/splash_16_9") : nullptr;
    rect = ST_SplashFit(width, height, image != nullptr);
    return image ? image : load("menu/splash");
}
