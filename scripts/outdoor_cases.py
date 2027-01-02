"""Outdoor ride fixtures for the maps and venues acceptance suites."""

import json
from math import radians


def outdoor_source(stop):
    return stop if isinstance(stop, str) else json.dumps(stop, ensure_ascii=False)


def grass(name, degrees):
    # Start on the pavement, 16 m from a service on the verge.
    return dict(name=name, entry="grass", heading=radians(degrees))


def outdoor_cases(suites):
    desktop, landscape, portrait = (1280, 720), (896, 414), (414, 896)
    if "maps" in suites:
        yield from (
            ("outdoor-whut", "whut", "bike", "鉴湖篮球场", desktop),
            ("outdoor-gdut", "gdut", "trail", "教学一号楼", portrait),
            ("outdoor-zzu", "zzu", "bike", "柳园 17 号楼", landscape),
            ("outdoor-park", "gdut", "trail", "南二路公园", portrait),
            ("outdoor-dragon", "gdut", "bike", "团结湖水湾", desktop),
            ("outdoor-stop", "whut", "bike", "樱花站台", landscape),
            ("outdoor-field", "whut", "bike", "跑道日出", desktop),
            ("outdoor-swans", "yuehai", "bike", "文山湖短堤", landscape),
            ("outdoor-books", "bloomsbury", "bike", "街角书店", portrait),
            ("outdoor-lotus", "shunde", "trail", "青云湖画舫", portrait),
            ("outdoor-meadow", "shunde2", "bike", "林间连弯", desktop),
            ("outdoor-sails", "tai-tam-tuk", "bike", "红帆湾", desktop),
            ("outdoor-dam", "tai-tam-tuk", "bike", "坝上晨光", desktop),
            ("outdoor-cottages", "tai-tam-tuk", "bike", "凤凰木下", desktop),
            # Supply only the start, expected length and destination. Steering
            # must follow the live guide from the street all the way to the pin.
            ("outdoor-promenade", "gdut", "trail",
             dict(name="南二路公园", x=-318, z=-301.04, heading=-1.391, meters=205.77), portrait),
            ("outdoor-track", "whut", "bike",
             dict(name="跑道日出", x=702, z=-733.04, heading=3.14159, meters=109.5), desktop),
            # The lakeside road measures 68.46 + 67.39 + 46.21 m between the
            # two projections. Allow for the 4 m shoulder at departure.
            ("outdoor-lake-dining", "yuehai", "bike",
             dict(name="文山湖餐厅", x=-128.1, z=214.4, heading=2.16, meters=186), desktop),
            ("outdoor-lake-hill", "yuehai", "bike",
             dict(name="杜鹃山路口", x=-230.4, z=308.7, heading=.48, meters=186), desktop),
            # Measure along the surveyed south and north approaches to
            # Queen Square, then across the clear corner 6 m before Cosmo Place.
            ("outdoor-tea-south", "bloomsbury", "bike",
             dict(name="街角茶摊", x=781.7, z=386.4, heading=-2.06520, meters=95.93), desktop),
            ("outdoor-tea-north", "bloomsbury", "bike",
             dict(name="街角茶摊", x=687.9, z=206.4, heading=1.09177, meters=127.93), portrait),
        )

    if "maps" not in suites and "venues" not in suites:
        return
    # Run these entrance and label regressions once, even for --full.
    yield from (
        ("outdoor-service", "whut", "bike", "飞马广场", desktop),
        ("outdoor-upper-lake", "yuehai", "bike", "上湖观景点", landscape),
        ("outdoor-lychee", "yuehai", "bike", "六月荔枝补给站", landscape),
        ("outdoor-dining", "yuehai", "trail", "文山湖餐厅", portrait),
        ("outdoor-hill", "yuehai", "bike", "杜鹃山路口", desktop),
        ("outdoor-malet", "bloomsbury", "bike", "工程学院正门", desktop),
        ("outdoor-tea", "bloomsbury", "bike", "街角茶摊", portrait),
        ("outdoor-theatre", "bloomsbury", "bike", "布卢姆斯伯里剧院", portrait),
        ("outdoor-grass", "whut", "trail", grass("智苑食堂", 249), portrait),
        # 62.03 m to the projection, then 9.82 m to the side. The final
        # clear turn starts 3 m before the projection on this approach.
        ("outdoor-canteen", "whut", "bike",
         dict(name="慧苑食堂", entry="grass", x=-934.32, z=250.24, heading=.75763, meters=69.30), desktop),
    )
    if "venues" not in suites:
        return
    yield from (
        ("venue-dila-dx", "whut", "bike", "滴蜡DX", portrait),
        ("venue-baigang-shops", "whut", "bike", "佰港城商业街", landscape),
        ("venue-yueyuan-canteen", "whut", "trail", grass("越苑食堂", 340), desktop),
        ("venue-yunyuan-canteen", "whut", "bike", grass("韵苑食堂", 136), portrait),
        ("venue-tianyuan-canteen", "whut", "bike", grass("恬苑食堂", 164), landscape),
        ("venue-shenziyuan-canteen", "whut", "trail", grass("莘子苑食堂", 60), portrait),
        ("venue-zhiyuan-service", "whut", "bike", grass("智园服务站", 63), desktop),
        ("venue-east-service", "whut", "trail", grass("东院生活服务点", 235), desktop),
        ("venue-nanhu-library", "whut", "bike", "南湖图书馆", portrait),
        ("venue-west-library", "whut", "bike", grass("西院图书馆", 157), landscape),
        ("venue-east-library", "whut", "trail", grass("东院图书馆", 59), portrait),
        ("venue-zhiyuan-dorm", "whut", "bike", grass("智园宿舍", 250), desktop),
        ("venue-south-library", "yuehai", "bike", "图书馆南馆", portrait),
        ("venue-memory", "yuehai", "bike", "荔园纪念点", desktop),
        ("venue-time-square", "yuehai", "trail", "时光广场", desktop),
        ("venue-north-library", "yuehai", "bike", "北馆还书点", portrait),
        ("venue-huiwen", "yuehai", "bike", "汇文楼文印点", landscape),
        ("venue-art", "yuehai", "trail", "汇萃楼毕业展", portrait),
        ("venue-loop", "yuehai", "bike", "毕业环校跑", desktop),
        ("venue-graduation", "yuehai", "trail", "毕业季摊位", desktop),
        ("venue-alumni", "yuehai", "bike", "校友广场", landscape),
        ("venue-lishan", "yuehai", "trail", "荔山餐厅", portrait),
        ("venue-litian", "yuehai", "bike", "荔天餐厅", desktop),
        ("venue-parcel", "yuehai", "trail", "东区自提柜", desktop),
        ("venue-south-sports", "yuehai", "bike", "运动场饮水点", portrait),
        ("venue-south-food", "yuehai", "trail", "南区餐厅", portrait),
        ("venue-south-dorm", "yuehai", "bike", "南区宿舍便利店", desktop),
        ("venue-zhixin", "yuehai", "trail", "致信楼骑行驿站", desktop),
        ("venue-park", "yuehai", "bike", "荔香公园导览点", portrait),
        ("venue-university", "yuehai", "bike", "园区咖啡车", landscape),
        ("venue-software", "yuehai", "trail", "街角简餐", portrait),
        ("venue-student-steps", "bloomsbury", "trail", "学生中心咖啡摊", desktop),
        ("venue-petrie", "bloomsbury", "bike", "皮特里博物馆", landscape),
        ("venue-torrington-books", "bloomsbury", "trail", "街角书摊", portrait),
        ("venue-huntley", "bloomsbury", "bike", "亨特利街小馆", desktop),
        ("venue-senate", "bloomsbury", "trail", "伦敦大学议事大楼", desktop),
        ("venue-museum-court", "bloomsbury", "bike", "大英博物馆前场", portrait),
        ("venue-library-yard", "bloomsbury", "trail", "大英图书馆前场", portrait),
        ("venue-gordon-rest", "bloomsbury", "bike", "戈登广场花园", desktop),
        # Follow the onward choice from the tea stand. The street network
        # via Old Gloucester Street measures 869.9 m including both offsets.
        ("venue-russell-stand", "bloomsbury", "bike",
         dict(name="罗素广场报亭", x=728, z=317, heading=-.48251, meters=869.9), desktop),
    )
