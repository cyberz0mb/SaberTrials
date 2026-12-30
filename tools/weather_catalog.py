"""Setup rows for the native weather controller, host permissions and camera lens."""
import json

STATES = '0=Clear|1=Partly cloudy|2=Overcast|3=Fog|4=Rain|5=Thunderstorm|6=Snow|7=Blizzard|8=Dust storm|9=Sandstorm'
LEVELS = '0=Low|1=Medium|2=High|3=Ultra'
SWITCH = '0=Off|1=On'


def settings():
    rows = []

    def row(name, label, group, default, low, high, help_text, choices='', tab=0, dependency=6):
        kind = 1 if choices == SWITCH else 2 if choices else 3
        text = [name, label, group, help_text, choices, str(default)]
        rows.append(' {' + ','.join(json.dumps(v) for v in text) +
                    f',{tab},{kind},0,{dependency},CVAR_ARCHIVE,{low},{high}' + '},')

    weather, atmosphere, environment = 'Dynamic weather', 'Atmospheric effects', 'Environment effects'
    row('st_weatherSource', 'Weather source', weather, -1, -1, 4,
        'Your selection resumes when you leave shared weather. Choose a player under Network / Shared weather.',
        '-1=Saved selection|0=Off|1=Map weather|2=Client weather|3=Server weather')
    conditions = [
        ('st_weatherType', 'sv_stWeatherType', 'Weather', weather, 0, 0, 9, 'Select an outdoor condition.', STATES),
        ('st_weatherIntensity', 'sv_stWeatherIntensity', 'Intensity (%)', weather, 75, 0, 100, 'Strength of the current weather.', ''),
        ('st_rainIntensity', 'sv_stRainIntensity', 'Rain intensity (%)', weather, 100, 0, 100, 'Scale rainfall and thunderstorms.', ''),
        ('st_snowIntensity', 'sv_stSnowIntensity', 'Snow intensity (%)', weather, 100, 0, 100, 'Scale snowfall and blizzards.', ''),
        ('st_weatherWind', 'sv_stWeatherWind', 'Wind strength (%)', weather, 25, 0, 100, 'Wind applied to precipitation and clouds.', ''),
        ('st_weatherWindDirection', 'sv_stWeatherWindDirection', 'Wind bearing (degrees)', weather, 0, 0, 359, 'Direction of horizontal travel.', ''),
        ('st_weatherTransition', 'sv_stWeatherTransition', 'Transition (seconds)', weather, 3, 0, 60, 'Fade between distinct weather states.', ''),
        ('st_weatherCycle', 'sv_stWeatherCycle', 'Weather cycle', weather, 0, 0, 1, 'Advance through a repeatable sequence.', SWITCH),
        ('st_weatherCycleSeconds', 'sv_stWeatherCycleSeconds', 'Cycle interval (seconds)', weather, 120, 15, 3600, 'Time between automatic state changes.', ''),
        ('st_weatherSeed', 'sv_stWeatherSeed', 'Weather seed', weather, 1, 0, 65535, 'Select a repeatable sequence.', ''),
        ('st_snowBuildRate', 'sv_stSnowBuildRate', 'Snow build rate (%)', environment, 35, 0, 100, 'Rate of snow settling on exposed surfaces.', ''),
        ('st_snowMaxDepth', 'sv_stSnowMaxDepth', 'Snow depth limit (%)', environment, 45, 0, 100, 'Maximum cosmetic depth on exposed geometry.', ''),
        ('st_snowMelting', 'sv_stSnowMelting', 'Snow melting', environment, 1, 0, 1, 'Melt settled snow as weather changes.', SWITCH),
        ('st_snowMeltRate', 'sv_stSnowMeltRate', 'Snowmelt rate (%)', environment, 30, 0, 100, 'How quickly exposed snow recedes.', ''),
        ('st_surfaceDryRate', 'sv_stSurfaceDryRate', 'Surface drying (%)', environment, 35, 0, 100, 'How quickly wet surfaces dry during clear weather.', ''),
        ('st_weatherCloudCover', 'sv_stWeatherCloudCover', 'Cloud cover (%)', atmosphere, 55, 0, 100, 'Fraction of the outdoor sky covered by clouds.', ''),
    ]
    row('sv_stWeatherSync','Offer server weather','Host weather',0,0,1,'Advertise weather to players who choose Server weather.',SWITCH,4,0)
    row('sv_stWeatherPeers','Allow player weather sharing','Host weather',1,0,1,'Players on this server can invite each other to follow their weather.',SWITCH,4,0)
    row('sv_stWeatherTraces','Allow movement traces','Host weather',1,0,1,'Hosts can disable persistent cosmetic movement traces for everyone using Saber Trials.',SWITCH,4,0)
    for local,server,label,group,default,low,high,help_text,choices in conditions:
        row(local,label,group,default,low,high,help_text,choices)
        row(server,label,'Host weather',default,low,high,help_text,choices,4,0)
    lens = 'Lens effects'
    for name,label,default in [('r_stLens','Camera lens effects',0),('r_stLensWeather','Weather on lens',1),
                              ('r_stLensFirst','First person',1),('r_stLensThird','Third person',1),
                              ('r_stLensSpectator','Spectator lens',0)]:
        row(name,label,lens,default,0,1,'Camera effects are local and clear during cinematic capture.',SWITCH)
    for suffix,label,default in [('Moisture','Moisture',55),('Dirt','Dust and sand',35),('Glare','Light glare',35),
                                ('Bloom','Lens highlight bloom',25),('Distortion','Droplet refraction',20),('Persistence','Persistence',45)]:
        row('r_stLens'+suffix,label+' (%)',lens,default,0,100,'Adjust the camera lens response.')
    row('r_stLensQuality','Lens quality',lens,2,0,3,'Limit the number of camera droplets and grains.',LEVELS)
    row('st_effectPreset','Effects preset','Performance',7,0,7,'Choose a local effects budget. Competitive clears the lens.',
        '0=Classic|1=Competitive|2=Low|3=Medium|4=High|5=Ultra|6=Cinematic|7=Custom',dependency=0)
    row('st_effectAdaptive','Adaptive effects','Performance',0,0,1,'Adjust local effects when sustained frame times miss your target.',SWITCH,dependency=0)
    row('st_effectTargetFPS','Target FPS','Performance',120,30,360,'Target for adaptive effects during gameplay.',dependency=0)
    return rows
