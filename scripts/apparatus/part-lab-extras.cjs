'use strict';

/**
 * Exports 12 new `lab:*` apparatus specifications in Chemix #333333 2D orthographic
 * flat industrial line-art style (Qt QSvgRenderer safe: zero gradients, zero url(#...),
 * zero forbidden tags, zero legacy teal/slate colors).
 */
function extraLabAssets(C = {}, helpers = {}) {
  const r = helpers.r || ((n) => Number(Number(n).toFixed(3)));
  const esc = (s) =>
    String(s)
      .replace(/&/g, '&amp;')
      .replace(/</g, '&lt;')
      .replace(/>/g, '&gt;')
      .replace(/"/g, '&quot;');

  const wrap =
    helpers.wrapSvg ||
    ((id, title, w, h, body) =>
      `<?xml version="1.0" encoding="utf-8"?>\n<svg xmlns="http://www.w3.org/2000/svg" width="${r(w)}" height="${r(h)}" viewBox="0 0 ${r(w)} ${r(h)}">\n<title>${esc(title)}</title>\n${body}\n</svg>\n`);

  const P = {
    stroke: C.stroke || '#333333',
    inner: C.inner || '#4A4F55',
    tick: C.tick || '#8C929A',
    muted: C.muted || '#B8BCC2',
    glassTop: C.glassTop || C.glassEdge || '#FFFFFF',
    coolFill: C.coolFill || C.liquid || '#DCF0F7',
    liquidLine: C.liquidLine || '#7ECAE6',
    chassisTop: C.chassisTop || '#F3F4F6',
    chassisMid: C.chassisMid || '#E5E7EB',
    chassisBot: C.chassisBot || '#C8CDD3',
    metalDark: C.metalDark || '#7C828A',
    bezel: C.bezel || C.darkPanel || '#3A3E44',
    lcdBg: C.lcdBg || C.lcdPale || '#E6EEF2',
    lcdText: C.lcdText || C.lcdGreen || '#22252A',
    steelBlue: C.steelBlue || C.teal || '#3E74B4',
    crimson: C.crimson || C.redAccent || '#B8292F',
    cork: C.cork || '#C98A54',
    corkLight: C.corkLight || '#E4B879',
    corkDark: C.corkDark || '#9E6A2E',
    rubberMid: C.rubberMid || '#595E66',
    rubberDark: C.rubberDark || '#3A3E44',
    porcelainMid: C.porcelainMid || '#EFEFEF',
    ceramic: C.ceramic || '#D0B498',
    ptfe: C.ptfe || '#F5F6F8',
    glassSw: C.glassSw || 3.4,
  };

  const FONT = 'Segoe UI, Microsoft YaHei UI, Arial, sans-serif';
  const assets = [];

  // 19. lab:funnel-stand — 双孔 / 四孔木质漏斗架
  {
    const id = 'funnel-stand';
    const H = 192;
    const renderStand = (holeCount) => {
      const W = holeCount === 4 ? 294 : 210;
      const xs = holeCount === 4 ? [72, 122, 172, 222] : [78, 132];
      const base = `
        <rect x="14" y="168" width="${W - 28}" height="16" rx="3" fill="${P.cork}" stroke="${P.stroke}" stroke-width="2.2"/>
        <line x1="19" y1="171.5" x2="${W - 19}" y2="171.5" stroke="${P.corkLight}" stroke-width="1.8" stroke-linecap="round"/>
        <rect x="16" y="179" width="${W - 32}" height="3.5" rx="1" fill="${P.corkDark}" stroke="none"/>`;
      const leftX = 26;
      const rightX = W - 38;
      const pillars = [leftX, rightX]
        .map(
          (px) => `
          <rect x="${px}" y="34" width="12" height="134" rx="2" fill="${P.cork}" stroke="${P.stroke}" stroke-width="2.2"/>
          <rect x="${px + 2}" y="38" width="2.5" height="126" fill="${P.corkLight}" stroke="none"/>
          <path d="M${px - 1} 34 Q${px + 6} 24 ${px + 13} 34 Z" fill="${P.cork}" stroke="${P.stroke}" stroke-width="2.0" stroke-linejoin="round"/>
          <circle cx="${px + 6}" cy="60" r="3" fill="${P.corkDark}" stroke="${P.stroke}" stroke-width="1.2"/>`
        )
        .join('\n  ');
      const rail = `
        <rect x="18" y="52" width="${W - 36}" height="16" rx="3" fill="${P.cork}" stroke="${P.stroke}" stroke-width="2.2"/>
        <line x1="22" y1="55.5" x2="${W - 22}" y2="55.5" stroke="${P.corkLight}" stroke-width="1.5" stroke-linecap="round"/>`;
      const holes = xs
        .map(
          (fx) => `
          <path d="M${r(fx - 14)} 52 H${r(fx + 14)} L${r(fx + 9)} 66 H${r(fx - 9)} Z" fill="${P.corkDark}" stroke="${P.stroke}" stroke-width="1.8" stroke-linejoin="round"/>
          <path d="M${r(fx - 13)} 52 Q${r(fx)} 56.5 ${r(fx + 13)} 52" fill="none" stroke="${P.corkLight}" stroke-width="1.4" stroke-linecap="round"/>`
        )
        .join('\n  ');
      const ports = [
        ...xs.map((fx, i) => ({
          id: `funnel-${i + 1}`,
          x: fx,
          y: 52,
          dx: 0,
          dy: -1,
          type: 'surface',
          diameter: 28,
          segment: [r(fx - 14), 52, r(fx + 14), 52],
        })),
        { id: 'base', x: r(W / 2), y: 184, dx: 0, dy: 1, type: 'base', diameter: 0 },
      ];
      return {
        holeCount,
        width: W,
        height: H,
        svg: wrap(id, '漏斗架（双孔 / 四孔木质漏斗架）', W, H, `${pillars}\n  ${rail}\n  ${holes}\n  ${base}`),
        ports,
      };
    };

    const def2 = renderStand(2);
    const var4 = renderStand(4);
    assets.push({
      id,
      name: '漏斗架（双孔 / 四孔木质漏斗架）',
      category: '铁架与夹具',
      search: 'funnel stand 漏斗架 双孔漏斗架 四孔漏斗架 木质漏斗架 过滤支架 分液漏斗架',
      holeCount: 2,
      width: def2.width,
      height: def2.height,
      svg: def2.svg,
      ports: def2.ports,
      variants: [def2, var4],
    });
  }

  // 20. lab:circulating-water-vacuum-pump — 循环水式多用真空泵（SHZ-D III 型）
  {
    const id = 'circulating-water-vacuum-pump';
    const W = 240, H = 186;

    const barbLeft = `
      <rect x="28" y="48" width="9" height="16" rx="1.5" fill="${P.chassisBot}" stroke="${P.stroke}" stroke-width="1.8"/>
      <path d="M28 52 H18 L15 50.2 L12 52.2 L8 52 V60 L12 59.8 L15 61.8 L18 60 H28 Z" fill="${P.chassisTop}" stroke="${P.stroke}" stroke-width="2.0" stroke-linejoin="round"/>
      <line x1="8" y1="52" x2="8" y2="60" stroke="${P.stroke}" stroke-width="2.0" stroke-linecap="round"/>`;

    const barbTopRight = `
      <rect x="188" y="34" width="16" height="8" rx="1.5" fill="${P.chassisBot}" stroke="${P.stroke}" stroke-width="1.8"/>
      <path d="M192 34 V21 L190.2 18 L192.2 14.5 L192 10 H200 L199.8 14.5 L201.8 18 L200 21 V34 Z" fill="${P.chassisTop}" stroke="${P.stroke}" stroke-width="2.0" stroke-linejoin="round"/>
      <line x1="192" y1="10" x2="200" y2="10" stroke="${P.stroke}" stroke-width="2.0" stroke-linecap="round"/>`;

    const drawGauge = (cx, cy, needleDeg) => {
      const rad = (d) => ((d - 90) * Math.PI) / 180;
      const radLen = 13.5;
      let ticks = '';
      for (let i = 0; i <= 8; i++) {
        const deg = -125 + (250 * i) / 8;
        const a = rad(deg);
        const r1 = 14.5;
        const r2 = i % 2 === 0 ? 10.5 : 12.2;
        ticks += `<line x1="${r(cx + Math.cos(a) * r1)}" y1="${r(cy + Math.sin(a) * r1)}" x2="${r(cx + Math.cos(a) * r2)}" y2="${r(cy + Math.sin(a) * r2)}" stroke="${P.stroke}" stroke-width="${i % 2 === 0 ? 1.4 : 1.0}" stroke-linecap="round"/>`;
      }
      const na = rad(needleDeg);
      return `
        <circle cx="${cx}" cy="${cy}" r="18" fill="${P.bezel}" stroke="${P.stroke}" stroke-width="2.0"/>
        <circle cx="${cx}" cy="${cy}" r="15" fill="#FFFFFF" stroke="${P.inner}" stroke-width="1.1"/>
        ${ticks}
        <line x1="${cx}" y1="${cy}" x2="${r(cx + Math.cos(na) * radLen)}" y2="${r(cy + Math.sin(na) * radLen)}" stroke="${P.crimson}" stroke-width="2.0" stroke-linecap="round"/>
        <circle cx="${cx}" cy="${cy}" r="2.6" fill="${P.bezel}" stroke="none"/>`;
    };

    const feet = `
      <rect x="38" y="172" width="18" height="6" rx="2" fill="${P.bezel}" stroke="${P.stroke}" stroke-width="1.8"/>
      <rect x="184" y="172" width="18" height="6" rx="2" fill="${P.bezel}" stroke="${P.stroke}" stroke-width="1.8"/>`;

    const tank = `
      <rect x="34" y="102" width="172" height="70" rx="5" fill="#FFFFFF" stroke="${P.stroke}" stroke-width="2.4"/>
      <g data-role="default-liquid">
        <rect x="36" y="120" width="168" height="50" rx="3" fill="${P.coolFill}" stroke="none"/>
        <line x1="36" y1="120" x2="204" y2="120" stroke="${P.liquidLine}" stroke-width="2.0" stroke-linecap="round"/>
      </g>
      <rect x="70" y="128" width="22" height="36" rx="2" fill="${P.chassisMid}" stroke="${P.tick}" stroke-width="1.2"/>
      <rect x="148" y="128" width="22" height="36" rx="2" fill="${P.chassisMid}" stroke="${P.tick}" stroke-width="1.2"/>
      <line x1="42" y1="114" x2="50" y2="114" stroke="${P.tick}" stroke-width="1.3" stroke-linecap="round"/>
      <line x1="42" y1="132" x2="48" y2="132" stroke="${P.tick}" stroke-width="1.1" stroke-linecap="round"/>
      <line x1="42" y1="150" x2="50" y2="150" stroke="${P.tick}" stroke-width="1.3" stroke-linecap="round"/>
      <rect x="34" y="102" width="172" height="70" rx="5" fill="none" stroke="${P.stroke}" stroke-width="2.4"/>`;

    const head = `
      <rect x="44" y="33" width="26" height="9" rx="2" fill="${P.metalDark}" stroke="${P.stroke}" stroke-width="1.8"/>
      <rect x="28" y="42" width="184" height="62" rx="6" fill="${P.chassisMid}" stroke="${P.stroke}" stroke-width="2.4"/>
      <line x1="35" y1="46" x2="205" y2="46" stroke="${P.chassisTop}" stroke-width="2.2" stroke-linecap="round"/>
      <rect x="35" y="96" width="170" height="5" rx="1.5" fill="${P.chassisBot}" stroke="none"/>
      ${drawGauge(78, 72, -105)}
      ${drawGauge(126, 72, -92)}
      <rect x="164" y="61" width="16" height="22" rx="2.5" fill="${P.bezel}" stroke="${P.stroke}" stroke-width="1.6"/>
      <rect x="166.5" y="64" width="11" height="8" rx="1.2" fill="${P.crimson}" stroke="none"/>
      <circle cx="195" cy="72" r="4" fill="${P.steelBlue}" stroke="${P.stroke}" stroke-width="1.4"/>`;

    assets.push({
      id,
      name: '循环水式多用真空泵（SHZ-D III 型）',
      category: '真空与泵',
      search: 'SHZ-D 循环水式多用真空泵 水循环真空泵 减压抽滤泵 旋转蒸发仪真空源 负压双表真空泵',
      width: W,
      height: H,
      svg: wrap(id, '循环水式多用真空泵（SHZ-D III 型）', W, H, `${feet}\n  ${barbLeft}\n  ${barbTopRight}\n  ${tank}\n  ${head}`),
      ports: [
        {
          id: 'inlet-1',
          x: 8,
          y: 56,
          dx: -1,
          dy: 0,
          type: 'tube',
          diameter: 8,
          depth: 8,
          edge: [8, 52, 8, 60],
          segment: [38, 56, 8, 56],
        },
        {
          id: 'inlet-2',
          x: 196,
          y: 10,
          dx: 0,
          dy: -1,
          type: 'tube',
          diameter: 8,
          depth: 8,
          edge: [192, 10, 200, 10],
          segment: [196, 42, 196, 10],
        },
        { id: 'base', x: 120, y: 178, dx: 0, dy: 1, type: 'base', diameter: 0 },
      ],
    });
  }

  // 21. lab:cork-flask-ring — 烧瓶软木圈 / 软木垫圈
  {
    const id = 'cork-flask-ring';
    const W = 130, H = 44;
    const body = `
      <ellipse cx="65" cy="12" rx="44" ry="4.5" fill="${P.corkDark}" stroke="${P.stroke}" stroke-width="2.0"/>
      <path d="M21 12 L11 36 Q11 39 16 39 H114 Q119 39 119 36 L109 12 Q87 16 65 16 Q43 16 21 12 Z" fill="${P.cork}" stroke="${P.stroke}" stroke-width="2.2" stroke-linejoin="round"/>
      <path d="M25 17 Q65 20.5 105 17" fill="none" stroke="${P.corkLight}" stroke-width="1.6" stroke-linecap="round"/>
      <circle cx="34" cy="27" r="1.3" fill="${P.corkDark}" stroke="none"/>
      <circle cx="51" cy="31" r="1.4" fill="${P.corkDark}" stroke="none"/>
      <circle cx="78" cy="28" r="1.3" fill="${P.corkDark}" stroke="none"/>
      <circle cx="96" cy="32" r="1.4" fill="${P.corkDark}" stroke="none"/>`;
    assets.push({
      id,
      name: '烧瓶软木圈 / 软木垫圈',
      category: '铁架与夹具',
      search: 'cork ring flask stand 烧瓶软木圈 软木垫圈 圆底烧瓶底座 软木支撑圈',
      width: W,
      height: H,
      svg: wrap(id, '烧瓶软木圈 / 软木垫圈', W, H, body),
      ports: [
        { id: 'surface', x: 65, y: 12, dx: 0, dy: -1, type: 'surface', diameter: 0, segment: [28, 12, 102, 12] },
        { id: 'base', x: 65, y: 39, dx: 0, dy: 1, type: 'base', diameter: 0 },
      ],
    });
  }

  // 22. lab:bosshead-clamp — 十字夹（双顶丝铁夹接头）
  {
    const id = 'bosshead-clamp';
    const W = 96, H = 74;
    const body = `
      <rect x="6" y="34" width="16" height="6" rx="1.5" fill="${P.chassisBot}" stroke="${P.stroke}" stroke-width="1.8"/>
      <line x1="7" y1="26" x2="7" y2="48" stroke="${P.stroke}" stroke-width="3.2" stroke-linecap="round"/>
      <rect x="44" y="5" width="6" height="16" rx="1.5" fill="${P.chassisBot}" stroke="${P.stroke}" stroke-width="1.8"/>
      <line x1="36" y1="7" x2="58" y2="7" stroke="${P.stroke}" stroke-width="3.2" stroke-linecap="round"/>
      <path d="M22 18 H62 Q66 18 66 22 V52 Q66 56 62 56 H22 Q18 56 18 52 V22 Q18 18 22 18 Z" fill="${P.chassisMid}" stroke="${P.stroke}" stroke-width="2.2" stroke-linejoin="round"/>
      <rect x="24" y="14" width="8" height="46" rx="1.5" fill="${P.chassisTop}" stroke="${P.stroke}" stroke-width="1.8"/>
      <rect x="38" y="31" width="38" height="12" rx="2" fill="${P.bezel}" stroke="${P.stroke}" stroke-width="1.8"/>
      <circle cx="47" cy="37" r="4.5" fill="${P.chassisBot}" stroke="${P.stroke}" stroke-width="1.5"/>`;
    assets.push({
      id,
      name: '十字夹（双顶丝铁夹接头）',
      category: '铁架与夹具',
      search: 'bosshead clamp 十字夹 双顶丝夹 铁架台直角夹 夹具接头',
      width: W,
      height: H,
      svg: wrap(id, '十字夹（双顶丝铁夹接头）', W, H, body),
      ports: [
        { id: 'clamp', x: 26, y: 37, dx: -1, dy: 0, type: 'clamp', diameter: 8 },
        { id: 'rail', x: 68, y: 37, dx: 0, dy: -1, type: 'rail', diameter: 8, segment: [68, 22, 68, 52] },
      ],
    });
  }

  // 23. lab:three-prong-clamp — 三爪夹（冷凝管专用夹）
  {
    const id = 'three-prong-clamp';
    const W = 196, H = 56;
    const body = `
      <rect x="10" y="25.5" width="108" height="5" rx="2" fill="${P.chassisMid}" stroke="${P.stroke}" stroke-width="2.0"/>
      <rect x="10" y="23.5" width="12" height="9" rx="1.5" fill="${P.chassisBot}" stroke="${P.stroke}" stroke-width="1.6"/>
      <rect x="115" y="19" width="19" height="18" rx="3" fill="${P.chassisBot}" stroke="${P.stroke}" stroke-width="2.0"/>
      <line x1="124.5" y1="8" x2="124.5" y2="19" stroke="${P.stroke}" stroke-width="2.4" stroke-linecap="round"/>
      <rect x="118" y="6" width="13" height="5" rx="1.5" fill="${P.bezel}" stroke="${P.stroke}" stroke-width="1.5"/>
      <path d="M135 20 L152 7 H174 Q179 7 179 11 Q179 13.5 173 13.5 H154 L140 23 Z" fill="#2E5A8F" stroke="${P.stroke}" stroke-width="1.6" stroke-linejoin="round"/>
      <path d="M132 23 L148 13 H181 Q186 13 186 17 Q186 20 180 20 H151 L136 27 Z" fill="${P.steelBlue}" stroke="${P.stroke}" stroke-width="1.8" stroke-linejoin="round"/>
      <path d="M138 25 L153 16.5 H178" fill="none" stroke="${P.chassisTop}" stroke-width="1.4" stroke-linecap="round"/>
      <path d="M132 33 L148 45 H179 Q184 45 184 41 Q184 38 178 38 H151 L136 29 Z" fill="${P.steelBlue}" stroke="${P.stroke}" stroke-width="1.8" stroke-linejoin="round"/>
      <circle cx="132" cy="28" r="4.5" fill="${P.chassisTop}" stroke="${P.stroke}" stroke-width="1.6"/>`;
    assets.push({
      id,
      name: '三爪夹（冷凝管专用夹）',
      category: '铁架与夹具',
      search: 'three prong clamp 三爪夹 三指夹 冷凝管夹 烧瓶夹 包胶铁夹',
      width: W,
      height: H,
      svg: wrap(id, '三爪夹（冷凝管专用夹）', W, H, body),
      ports: [
        { id: 'clamp', x: 10, y: 28, dx: -1, dy: 0, type: 'clamp', diameter: 8 },
        { id: 'grip', x: 168, y: 28, dx: 1, dy: 0, type: 'grip', diameter: 26 },
      ],
    });
  }

  // 24. lab:vertical-pipette-stand — 立式多孔移液管架 / 旋转移液管架
  {
    const id = 'vertical-pipette-stand';
    const W = 156, H = 220;
    const holeXs = [30, 48, 66, 90, 108, 126];
    const slots = holeXs
      .map(
        (hx) => `
        <rect x="${hx - 4.5}" y="39" width="9" height="10" rx="2" fill="${P.bezel}" stroke="${P.stroke}" stroke-width="1.2"/>
        <ellipse cx="${hx}" cy="159" rx="4" ry="2.2" fill="${P.chassisBot}" stroke="${P.tick}" stroke-width="1.0"/>`
      )
      .join('\n  ');
    const body = `
      <rect x="74" y="14" width="8" height="184" rx="2" fill="${P.chassisBot}" stroke="${P.stroke}" stroke-width="2.0"/>
      <line x1="76.5" y1="18" x2="76.5" y2="194" stroke="${P.chassisTop}" stroke-width="1.6" stroke-linecap="round"/>
      <rect x="71" y="9" width="14" height="7" rx="2.5" fill="${P.metalDark}" stroke="${P.stroke}" stroke-width="1.8"/>
      <path d="M22 200 Q78 194 134 200 L138 210 H18 Z" fill="${P.chassisMid}" stroke="${P.stroke}" stroke-width="2.2" stroke-linejoin="round"/>
      <rect x="26" y="210" width="16" height="4" rx="1.5" fill="${P.bezel}"/>
      <rect x="114" y="210" width="16" height="4" rx="1.5" fill="${P.bezel}"/>
      <rect x="24" y="155" width="108" height="11" rx="4" fill="${P.ptfe}" stroke="${P.stroke}" stroke-width="2.0"/>
      <rect x="16" y="38" width="124" height="13" rx="4" fill="${P.ptfe}" stroke="${P.stroke}" stroke-width="2.2"/>
      <circle cx="78" cy="44.5" r="5" fill="${P.chassisBot}" stroke="${P.stroke}" stroke-width="1.6"/>
      ${slots}`;
    assets.push({
      id,
      name: '立式多孔移液管架 / 旋转移液管架',
      category: '铁架与夹具',
      search: 'vertical pipette stand 移液管架 立式多孔移液管架 旋转移液管架 滴定管架',
      width: W,
      height: H,
      svg: wrap(id, '立式多孔移液管架 / 旋转移液管架', W, H, body),
      ports: [
        ...holeXs.map((hx, idx) => ({
          id: `rack-${idx + 1}`,
          x: hx,
          y: 40,
          dx: 0,
          dy: -1,
          type: 'rack',
          diameter: 14,
        })),
        { id: 'base', x: 78, y: 214, dx: 0, dy: 1, type: 'base', diameter: 0 },
      ],
    });
  }

  // 25. lab:glass-tissue-homogenizer — 玻璃组织匀浆器（Potter-Elvehjem / Dounce 匀浆管）
  {
    const id = 'glass-tissue-homogenizer';
    const W = 76, H = 226;
    const cx = 38;
    const frostBand = `
      <rect x="25" y="150" width="26" height="36" fill="${P.chassisTop}" stroke="none"/>
      <line x1="26" y1="156" x2="50" y2="156" stroke="${P.tick}" stroke-width="1.0" stroke-dasharray="2 2"/>
      <line x1="26" y1="164" x2="50" y2="164" stroke="${P.tick}" stroke-width="1.0" stroke-dasharray="2 2"/>
      <line x1="26" y1="172" x2="50" y2="172" stroke="${P.tick}" stroke-width="1.0" stroke-dasharray="2 2"/>
      <line x1="26" y1="180" x2="50" y2="180" stroke="${P.tick}" stroke-width="1.0" stroke-dasharray="2 2"/>`;
    const pestle = `
      <rect x="12" y="13" width="52" height="9" rx="4.5" fill="${P.ptfe}" stroke="${P.stroke}" stroke-width="2.2"/>
      <rect x="35.5" y="22" width="5" height="128" fill="${P.ptfe}" stroke="${P.stroke}" stroke-width="1.8"/>
      <path d="M28 150 H48 L47 184 Q47 195 38 195 Q29 195 29 184 Z" fill="${P.chassisMid}" stroke="${P.stroke}" stroke-width="2.0" stroke-linejoin="round"/>`;
    const tube = `
      <path d="M19 78 Q23 82 23 88 V186 A15 18 0 0 0 53 186 V88 Q53 82 57 78" fill="none" stroke="${P.stroke}" stroke-width="${P.glassSw}" stroke-linecap="round" stroke-linejoin="round"/>
      <line x1="27" y1="92" x2="27" y2="146" stroke="${P.muted}" stroke-width="1.4" stroke-linecap="round"/>`;
    assets.push({
      id,
      name: '玻璃组织匀浆器（Potter-Elvehjem / Dounce 匀浆管）',
      category: '取样与离心',
      search: 'glass tissue homogenizer Potter Elvehjem Dounce 玻璃组织匀浆器 研磨匀浆管 细胞破碎匀浆棒',
      width: W,
      height: H,
      svg: wrap(id, '玻璃组织匀浆器（Potter-Elvehjem / Dounce 匀浆管）', W, H, `${frostBand}\n  ${pestle}\n  ${tube}`),
      ports: [
        { id: 'mouth', x: cx, y: 78, dx: 0, dy: -1, type: 'mouth', diameter: 38, depth: 24, edge: [19, 78, 57, 78], target: [cx, 196] },
        { id: 'base', x: cx, y: 214, dx: 0, dy: 1, type: 'base', diameter: 0 },
      ],
    });
  }

  // 26. lab:weighing-paper — 方形折叠称量纸
  {
    const id = 'weighing-paper';
    const W = 130, H = 68;
    const body = `
      <polygon points="12,34 65,12 118,34 65,58" fill="#FFFFFF" stroke="${P.stroke}" stroke-width="2.2" stroke-linejoin="round"/>
      <polygon points="12,34 65,48 118,34 65,58" fill="${P.chassisTop}" stroke="none"/>
      <polygon points="12,34 65,12 118,34 65,58" fill="none" stroke="${P.stroke}" stroke-width="2.2" stroke-linejoin="round"/>
      <line x1="16" y1="34" x2="114" y2="34" stroke="${P.muted}" stroke-width="1.3" stroke-dasharray="4 3"/>
      <line x1="65" y1="15" x2="65" y2="55" stroke="${P.muted}" stroke-width="1.3" stroke-dasharray="4 3"/>
      <path d="M58 15 Q65 11 72 15" fill="none" stroke="${P.tick}" stroke-width="1.2" stroke-linecap="round"/>`;
    assets.push({
      id,
      name: '方形折叠称量纸',
      category: '称量与精密测量',
      search: 'weighing paper 方形折叠称量纸 硫酸纸 称样纸 天平称量纸',
      width: W,
      height: H,
      svg: wrap(id, '方形折叠称量纸', W, H, body),
      ports: [
        { id: 'surface', x: 65, y: 34, dx: 0, dy: -1, type: 'surface', diameter: 0, segment: [30, 34, 100, 34] },
        { id: 'base', x: 65, y: 58, dx: 0, dy: 1, type: 'base', diameter: 0 },
      ],
    });
  }

  // 27. lab:filter-paper-box — 定性 / 定量滤纸盒
  {
    const id = 'filter-paper-box';
    const W = 136, H = 112;
    const body = `
      <circle cx="68" cy="48" r="36" fill="${P.porcelainMid}" stroke="${P.stroke}" stroke-width="2.0"/>
      <circle cx="68" cy="51" r="32" fill="#FFFFFF" stroke="${P.muted}" stroke-width="1.4"/>
      <path d="M40 34 A31 31 0 0 1 96 34" fill="none" stroke="${P.tick}" stroke-width="1.2" stroke-linecap="round"/>
      <rect x="16" y="42" width="104" height="58" rx="4" fill="${P.chassisTop}" stroke="${P.stroke}" stroke-width="2.2"/>
      <path d="M16 46 Q16 42 20 42 H116 Q120 42 120 46 V57 H16 Z" fill="${P.steelBlue}" stroke="${P.stroke}" stroke-width="2.0" stroke-linejoin="round"/>
      <rect x="24" y="63" width="88" height="29" rx="2.5" fill="#FFFFFF" stroke="${P.muted}" stroke-width="1.3"/>
      <text x="68" y="81" data-field="label" data-max-width="82" fill="${P.stroke}" stroke="none" font-family="${FONT}" font-size="8.6" font-weight="700" text-anchor="middle">定性滤纸 Ø11 cm</text>`;
    assets.push({
      id,
      name: '定性 / 定量滤纸盒',
      category: '过滤与萃取',
      search: 'filter paper box 定性滤纸盒 定量滤纸 圆形滤纸 慢速 中速 快速滤纸',
      width: W,
      height: H,
      svg: wrap(id, '定性 / 定量滤纸盒', W, H, body),
      ports: [{ id: 'base', x: 68, y: 100, dx: 0, dy: 1, type: 'base', diameter: 0 }],
    });
  }

  // 28. lab:buchner-rubber-cone — 布氏漏斗锥形橡胶抽滤垫圈
  {
    const id = 'buchner-rubber-cone';
    const W = 84, H = 52;
    // Upper collar rim open [25..59] at y=8 (d=34), stepped outer wall width 46 [19..65] at y=22 (plug)
    const body = `
      <rect x="15" y="8" width="54" height="9" rx="2.5" fill="${P.rubberMid}" stroke="${P.stroke}" stroke-width="2.2"/>
      <rect x="25" y="8" width="34" height="5" rx="1" fill="${P.bezel}" stroke="${P.stroke}" stroke-width="1.4"/>
      <path d="M18 17 L19 23 L21.5 29 L24 37 L27.5 46 H56.5 L60 37 L62.5 29 L65 23 L66 17 Z" fill="${P.rubberMid}" stroke="${P.stroke}" stroke-width="2.2" stroke-linejoin="round"/>
      <line x1="20" y1="24" x2="64" y2="24" stroke="${P.rubberDark}" stroke-width="1.6"/>
      <line x1="22" y1="32" x2="62" y2="32" stroke="${P.rubberDark}" stroke-width="1.6"/>
      <line x1="25" y1="39" x2="59" y2="39" stroke="${P.rubberDark}" stroke-width="1.6"/>`;
    assets.push({
      id,
      name: '布氏漏斗锥形橡胶抽滤垫圈',
      category: '塞子与夹具',
      search: 'buchner rubber cone filtervac collar adapter 布氏漏斗橡胶垫圈 锥形抽滤橡胶塞 抽滤瓶密封圈',
      width: W,
      height: H,
      svg: wrap(id, '布氏漏斗锥形橡胶抽滤垫圈', W, H, body),
      ports: [
        { id: 'mouth', x: 42, y: 8, dx: 0, dy: -1, type: 'mouth', diameter: 34, depth: 18, edge: [25, 8, 59, 8], target: [42, 42] },
        { id: 'plug', x: 42, y: 22, dx: 0, dy: 1, type: 'plug', diameter: 46, depth: 24, edge: [19, 22, 65, 22] },
      ],
    });
  }

  // 29. lab:lens-cleaning-paper — 擦镜纸（镜头纸本）
  {
    const id = 'lens-cleaning-paper';
    const W = 140, H = 92;
    const body = `
      <rect x="16" y="25" width="110" height="55" rx="2.5" fill="${P.chassisMid}" stroke="${P.stroke}" stroke-width="2.0"/>
      <path d="M28 25 L124 25 L121 15 Q74 10 28 20 Z" fill="#FFFFFF" stroke="${P.muted}" stroke-width="1.5" stroke-linejoin="round"/>
      <rect x="16" y="25" width="106" height="51" rx="2" fill="#FFFFFF" stroke="${P.stroke}" stroke-width="2.0"/>
      <line x1="20" y1="78" x2="124" y2="78" stroke="${P.muted}" stroke-width="1.2"/>
      <rect x="14" y="23" width="20" height="57" rx="2" fill="${P.chassisBot}" stroke="${P.stroke}" stroke-width="2.0"/>
      <line x1="21" y1="34" x2="21" y2="43" stroke="${P.stroke}" stroke-width="2.2" stroke-linecap="round"/>
      <line x1="21" y1="59" x2="21" y2="68" stroke="${P.stroke}" stroke-width="2.2" stroke-linecap="round"/>
      <rect x="44" y="37" width="68" height="28" rx="2.5" fill="${P.chassisTop}" stroke="${P.muted}" stroke-width="1.3"/>
      <text x="78" y="55" data-field="label" data-max-width="62" fill="${P.stroke}" stroke="none" font-family="${FONT}" font-size="10.5" font-weight="700" text-anchor="middle">擦镜纸</text>`;
    assets.push({
      id,
      name: '擦镜纸（镜头纸本）',
      category: '实验台与通用工具',
      search: 'lens cleaning paper 擦镜纸 镜头纸 物镜清洁纸 光学拭镜纸',
      width: W,
      height: H,
      svg: wrap(id, '擦镜纸（镜头纸本）', W, H, body),
      ports: [{ id: 'base', x: 70, y: 80, dx: 0, dy: 1, type: 'base', diameter: 0 }],
    });
  }

  // 30. lab:boiling-chips — 沸石（碎瓷片）
  {
    const id = 'boiling-chips';
    const W = 120, H = 64;
    const chip = (pts, fill, dotX, dotY) => `
      <polygon points="${pts}" fill="${fill}" stroke="${P.stroke}" stroke-width="1.8" stroke-linejoin="round"/>
      <circle cx="${dotX}" cy="${dotY}" r="1.1" fill="${P.tick}" stroke="none"/>
      <circle cx="${r(dotX + 4)}" cy="${r(dotY - 2)}" r="0.9" fill="${P.tick}" stroke="none"/>`;
    const body = [
      chip('24,44 33,28 50,31 46,49 28,50', P.porcelainMid, 36, 39),
      chip('48,29 64,20 79,28 73,42 52,41', P.ceramic, 62, 31),
      chip('74,36 92,28 100,42 89,51 73,47', P.porcelainMid, 85, 40),
      chip('38,44 55,37 68,45 62,54 41,53', '#DFDFDC', 52, 46),
      chip('62,43 79,40 86,51 71,54 60,50', P.ceramic, 72, 48),
      chip('18,48 27,39 36,46 31,54 19,53', '#DFDFDC', 25, 48),
    ].join('\n');
    assets.push({
      id,
      name: '沸石（碎瓷片）',
      category: '物质与填充',
      search: 'boiling chips bumping granules 沸石 碎瓷片 素烧瓷片 防暴沸 助沸物',
      width: W,
      height: H,
      svg: wrap(id, '沸石（碎瓷片）', W, H, body),
      ports: [{ id: 'contents', x: 60, y: 44, dx: 0, dy: 1, type: 'contents', diameter: 0 }],
    });
  }

  return assets;
}

extraLabAssets.extraLabAssets = extraLabAssets;
module.exports = extraLabAssets;
