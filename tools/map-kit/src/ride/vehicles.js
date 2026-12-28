// Paints and mesh variants used by the vehicle baker.
export const bicyclePaints = {
  classic: { name: '荔园青', color: '#29746d', shade: '#245449', highlight: '#3a887b' },
  shared: { name: '共享单车黄', color: '#e8ad25', shade: '#9e7420', highlight: '#f1cc46' },
  bay: { name: '海湾蓝', color: '#3f79b1', shade: '#2b4b71', highlight: '#6da8da' },
  red: { name: '赤霞红', color: '#b95544', shade: '#77352e', highlight: '#dc7463' },
  white: { name: '云白', color: '#d7d8ce', shade: '#a5ab9e', highlight: '#f2f0e5' },
  amethyst: { name: '紫水晶 限定', color: '#7e4cb8', shade: '#4d2b78', highlight: '#b382f0', unlock: '6金/1紫' },
  obsidian: { name: '暗曜金 大师', color: '#2a2931', shade: '#18171d', highlight: '#e0b84f', unlock: '紫牌' },
};

export const bicycleStyles = {
  category: { label: '自行车门类', choices: { campus: '校园通勤', road: '气动公路', climb: '轻量爬坡', gravel: '砾石越野' } },
  rim: { label: '轮组', choices: { auto: '随门类', spokes: '经典辐条', deep: '深框碳刀' } },
  sidewall: { label: '胎壁', choices: { black: '经典全黑', tan: '复古黄边' } },
  accessory: { label: '配饰', choices: { none: '无配饰', bottle: '车架水壶', basket: '校园前篮', computer: '码表支架' } },
  trim: { label: '把带与坐垫', choices: { coal: '深炭黑', brown: '复古棕', orange: '亮橙' } },
};

export function bicycleStyle(look) {
  return Object.fromEntries(Object.entries(bicycleStyles).map(([key, { choices }]) => {
    const value = look?.[key];
    return [key, typeof value === 'string' && Object.hasOwn(choices, value) ? value : Object.keys(choices)[0]];
  }));
}
