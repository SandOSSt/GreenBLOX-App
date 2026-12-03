// GreenBlox Social API client.
// Talks to the GreenBlox Studio backend (Next.js, studio).
//
// The backend base URL is resolved at call time by src/config/server.ts, which
// handles BOTH the browser case (derive from the current page host) and the
// packaged desktop case (a host picked in the connect screen — e.g. a friend's
// Radmin IP). Never cache it in a module-level constant.

import { getApiBase } from "../config/server";

export type SocialUser = {
  id: number;
  name: string;
  email: string;
  avatarColor: string;
  /** Админ-поля, приходящие со студии: роль, статус (бан), баланс. */
  role?: string;
  status?: string;
  balance?: number;
  /** Подписка GreenBlox Premium: флаг для значка и полный статус подписки. */
  premium?: boolean;
  premiumStatus?: PremiumStatus | null;
};

export type PlayerStatus = "online" | "in_game" | "in_studio" | "offline";

export type FriendSession = {
  id: string;
  code: string;
  placeId: string;
  placeTitle: string;
};

export type FriendEntry = {
  id: number;
  name: string;
  avatarColor: string;
  status: PlayerStatus;
  session?: FriendSession;
  /** У друга активна подписка Premium — золотой значок в списке друзей. */
  premium?: boolean;
};

export type FriendRequestEntry = {
  requestId: number;
  id: number;
  name: string;
  avatarColor: string;
};

export type SearchResult = {
  id: number;
  name: string;
  avatarColor: string;
  status?: PlayerStatus;
  session?: FriendSession;
  premium?: boolean;
};

export type RemotePlayer = {
  userId: number;
  name: string;
  avatarColor: string;
  pos: { x: number; y: number; z: number };
  face?: number;
  grounded?: boolean;
  coins?: number;
  deaths?: number;
  stage?: number;
  won?: boolean;
  /** Custom avatar colors (hex strings per body part) from the remote player's panel. */
  avatarColors?: RemoteAvatarColors;
  /** Надетые предметы (тип + визуальные данные, без тяжёлых model-полей) — чтобы
   *  другой игрок видел их на remote-аватаре. Отправляются только при смене. */
  equippedItems?: RemoteEquippedItem[];
  /** Короткая сигнатура надетых предметов — удалённый клиент сравнивает её,
   *  чтобы пере-применять меши только при реальной смене (а не каждый тик). */
  equippedKey?: string;
  /** Активна ли у игрока подписка Premium — золотой значок у ника в игре. */
  premium?: boolean;
};

export type RemoteAvatarColors = {
  head: string;
  torso: string;
  leftArm: string;
  rightArm: string;
  leftLeg: string;
  rightLeg: string;
  shirt: string;
};

/** Лёгкое представление надетого предмета, синхронизируемое другому игроку:
 *  тип + визуальные данные. Тяжёлые modelData/modelFormat/modelName вырезаются,
 *  чтобы не гонять мегабайты base64 в каждом 50-мс sync-тике; вместо этого
 *  передаётся `itemId`, по которому удалённый клиент ДОГРУЖАЕТ полные данные
 *  (включая модель FBX/GLB) из каталога и кэширует их — так импортированная
 *  модель реально видна у другого игрока, а не процедурный фолбэк. */
export type RemoteEquippedItem = {
  type: CatalogItemType;
  /** Id предмета каталога — по нему удалённый клиент получает полные данные. */
  itemId?: number;
  data: Record<string, unknown>;
};

export type SessionChatMessage = {
  id: string;
  sessionId: string;
  userId: number;
  name: string;
  avatarColor: string;
  text: string;
  createdAt: number;
};

export type ChatMessage = {
  id: number;
  fromId: number;
  toId: number;
  text: string;
  read: boolean;
  createdAt: string;
};

export type ChatThread = {
  peerId: number;
  name: string;
  avatarColor: string;
  lastMessage: string;
  lastAt: string;
  unread: number;
};

/** Карта, созданная игроком в студии (секция «Карты создателя» профиля). */
export type CreatorProject = {
  id: number;
  title: string;
  description: string;
  thumbnail: string;
  genre: string;
  version: string;
  viewsCount: number;
  likesCount: number;
  updatedAt: number;
  /** Лайкнул ли этот проект текущий зритель. */
  likedByMe: boolean;
};

/** Тип предмета каталога аватаров (Roblox-подобный). */
export type CatalogItemType = "hat" | "face" | "shirt" | "pants" | "accessory" | "gear";

/** Предмет каталога аватаров (создаётся в Studio, одобряется админом).
 *  Содержит визуальные данные для 3D-предпросмотра и цену в GBX. */
export type CatalogItem = {
  id: number;
  ownerId: number;
  /** Имя создателя предмета (users.name) — подпись «Создатель» в магазине. */
  ownerName?: string;
  name: string;
  description: string;
  type: CatalogItemType;
  thumbnail: string;
  data: Record<string, unknown>;
  /** Исходные данные из каталога (без per-wearer transform) — для кнопки
   *  «Сбросить» в редакторе положения. */
  baseData?: Record<string, unknown>;
  price: number;
  status: string;
  createdAt: string;
  /** Редкий (limited) предмет — торговать ими можно только с Premium. */
  limited?: boolean;
  /** Куплен ли предмет текущим пользователем. */
  owned: boolean;
  /** Надет ли предмет текущим пользователем (в соответствующий слот). */
  equipped: boolean;
};

/** Положение подвижного предмета (hat/accessory/gear) на теле аватара —
 *  offset/rotation/scale, которые игрок задаёт в редакторе. Хранится per-user. */
export type ItemTransform = {
  offset: { x: number; y: number; z: number };
  rotation: { x: number; y: number; z: number };
  scale: { x: number; y: number; z: number };
};

/** Ответ каталога: список предметов + итоговый баланс (для обновления хедера). */
export type CatalogListResponse = {
  items: CatalogItem[];
  balance?: number;
};

/** Результат покупки предмета (сервер возвращает новый баланс). */
export type CatalogBuyResponse = {
  ok: boolean;
  message: string;
  balance: number;
  item: CatalogItem;
};

/** Позиция витрины GB (пакеты и подписки GreenBlox Premium). */
export type GbPackage = {
  id: string;
  group: "bonus" | "pack" | "premium";
  /** Сколько GB зачисляется на баланс. */
  gb: number;
  /** Номинал без бонуса — рисуется зачёркнутым. */
  old: number;
  /** Размер бонуса («+ N more»). */
  more: number;
  /** Цена в рублях (демо-оплата). */
  rub: string;
  /** Месячное начисление для подписок Premium. */
  gbPerMonth?: number;
};

export type WalletCatalog = {
  bonus: GbPackage[];
  packs: GbPackage[];
  premium: GbPackage[];
};

export type WalletPurchaseResponse = {
  ok: boolean;
  balance: number;
  added: number;
  message: string;
  /** Размер +10% бонуса Premium при покупке GB (0 — бонуса не было). */
  bonus?: number;
  /** Обновлённый статус подписки (приходит при purchase_premium). */
  premium?: PremiumStatus;
};

/** Ступень подписки GreenBlox Premium (каталог с сервера). */
export type PremiumTier = {
  id: string;
  gbPerMonth: number;
  rub: string;
};

/** Публичный статус подписки — как его отдаёт /api/premium. */
export type PremiumStatus = {
  active: boolean;
  tier: string;
  gbPerMonth: number;
  until: number;
  daysLeft: number;
  autoRenew: boolean;
  badge: boolean;
  bonusPercent: number;
  sellCommission: number;
  canTrade: boolean;
  lastGrant: number;
  nextGrantAt: number;
  canClaim: boolean;
  since: number;
};

/** Ответ GET /api/premium: каталог ступеней + статус игрока (null без входа). */
export type PremiumInfo = {
  tiers: PremiumTier[];
  status: PremiumStatus | null;
};

/** Ответ POST /api/premium (claim / cancel / resume). */
export type PremiumActionResult = {
  ok: boolean;
  status: PremiumStatus;
  balance?: number;
  added?: number;
  message: string;
};

/** Предмет в предложении обмена (лёгкая карточка). */
export type TradeItem = {
  id: number;
  name: string;
  type: string;
  thumbnail: string;
};

/** Предложение обмена редкими предметами между игроками. */
export type TradeOffer = {
  id: number;
  fromId: number;
  fromName: string;
  toId: number;
  toName: string;
  offerItem: TradeItem;
  requestItem: TradeItem | null;
  status: "pending" | "accepted" | "declined" | "cancelled" | string;
  createdAt: number;
  /** Отправлено мной (true) или мне (false). */
  outgoing: boolean;
};

/** Ответ GET /api/trade. */
export type TradeListResponse = {
  canTrade: boolean;
  offers: TradeOffer[];
  /** Limited-предметы выбранного игрока — приходит, если GET шёл с ?userId=. */
  partnerItems?: TradeItem[];
};

/** Персональное уведомление игрока в колокольчике лаунчера:
 *  подарок GBX, выданная роль, начисление от администрации. */
export type UserNotificationType = "gift" | "role" | "system";

export type UserNotification = {
  id: string;
  userId: number;
  type: UserNotificationType;
  title: string;
  text: string;
  meta?: Record<string, unknown>;
  read: boolean;
  createdAt: string;
};

/** Событие, запущенное в админ-панели и показываемое карточкой на главной. */
export type GreenbloxEvent = {
  id: string;
  title: string;
  description: string;
  type: "community" | "competition" | "double_xp" | string;
  startAt: string;
  endAt: string;
  status: "active" | "scheduled" | "completed" | string;
  reward: number;
};

/** Маппинг слота аватара по типу предмета — для unequip. */
export const CATALOG_SLOT_BY_TYPE: Record<CatalogItemType, string> = {
  hat: "hat",
  face: "face",
  shirt: "shirt",
  pants: "pants",
  accessory: "accessory",
  gear: "gear",
};

export type SessionInfo = {
  id: string;
  code: string;
  placeId: string;
  placeTitle: string;
  placeRevision?: string;
  hostName: string;
  hostUserId: number;
  createdAt: number;
  maxPlayers?: number;
  players: RemotePlayer[];
};

/** Публичная копия профиля пользователя, видимая друзьям. */
export type PublicProfile = {
  id: number;
  name: string;
  avatarColor: string;
  handle: string;
  bio: string;
  coverStyle: string;
  statusQuote: string;
  joinedAt: number;
  status: PlayerStatus;
  session?: FriendSession | null;
  stats: {
    totalPlays: number;
    gamesPlayed: number;
    friends: number;
    totalCoins: number;
    totalDeaths: number;
    totalTimeSec: number;
    wins: number;
    playedGames: {
      gameId: string;
      count: number;
      lastPlayedAt: number;
      totalCoins: number;
      totalDeaths: number;
      totalTimeSec: number;
      bestStage: number;
      wins: number;
    }[];
  };
  level: { level: number; xp: number; currentXp: number; maxXp: number };
  /** Является ли просматриваемый пользователь моим другом. */
  isFriend: boolean;
  /** Состояние заявки между мной и этим пользователем. */
  friendRequest: "none" | "pending_out" | "pending_in" | "accepted";
  /** Общие друзья (пересечение моих друзей и друзей профиля). */
  mutualFriends: { id: number; name: string; avatarColor: string }[];
  /** Полный список друзей профиля. */
  friendsList: { id: number; name: string; avatarColor: string }[];
  /** Карты, созданные игроком в студии (только опубликованные). */
  creatorProjects: CreatorProject[];
  /** Активна ли у игрока подписка Premium — золотой значок в профиле. */
  premium?: boolean;
};

/** Итог одной игровой сессии для синхронизации на сервер. */
export type GameStatSync = {
  gameId: string;
  count?: number;
  lastPlayedAt?: number;
  coins?: number;
  deaths?: number;
  timeSec?: number;
  stage?: number;
  won?: boolean;
};

export type FriendsResponse = {
  friends: FriendEntry[];
  incoming: FriendRequestEntry[];
  outgoing: FriendRequestEntry[];
};

const TOKEN_KEY = "greenblox-token";

/** Событие, которое лаунчер слушает в App.tsx: «токен протух на сервере».
 *  request() диспатчит его при любом 401, после чего App делает чистый
 *  возврат на экран логина (session + token сбрасываются). */
export const AUTH_FAIL_EVENT = "gb-auth-fail";

/** Диспатчим событие не чаще одного раза за «эпоху» токена: если десятки
 *  параллельных запросов одновременно получают 401, они не спамят слушателя. */
let authFailNotified = false;

export function getToken(): string | null {
  return localStorage.getItem(TOKEN_KEY);
}

export function setToken(token: string) {
  localStorage.setItem(TOKEN_KEY, token);
  // Новый токен — новая эпоха: следующая 401-волна снова оповестит.
  authFailNotified = false;
}

export function clearToken() {
  localStorage.removeItem(TOKEN_KEY);
  authFailNotified = false;
}

function reportAuthFailure() {
  if (authFailNotified) return;
  authFailNotified = true;
  clearToken();
  try {
    window.dispatchEvent(new Event(AUTH_FAIL_EVENT));
  } catch {
    /* среда без window (SSR/тесты) — игнорируем */
  }
}

class ApiError extends Error {
  status: number;
  constructor(message: string, status: number) {
    super(message);
    this.status = status;
  }
}

async function request<T>(path: string, init: RequestInit = {}): Promise<T> {
  const headers: Record<string, string> = {
    "Content-Type": "application/json",
    ...(init.headers as Record<string, string>),
  };
  const token = getToken();
  if (token) headers["x-gbtoken"] = token;

  const res = await fetch(`${getApiBase()}${path}`, { ...init, headers });
  let body: any = null;
  try {
    body = await res.json();
  } catch {
    /* empty body */
  }
  if (!res.ok) {
    if (res.status === 401) reportAuthFailure();
    throw new ApiError(body?.error ?? `Ошибка API (${res.status})`, res.status);
  }
  return body as T;
}

export const socialApi = {
  /** Register or login by email+password (name on register).
   *  Returns a session with a persistent token. */
  async auth(email: string, password: string, name?: string, birthDate?: string, gender?: string): Promise<{ user: SocialUser; token: string }> {
    const data = await request<{ user: SocialUser; token: string }>("/api/social", {
      method: "POST",
      body: JSON.stringify({
        email,
        password,
        name: name?.trim() || undefined,
        birthDate: birthDate || undefined,
        gender: gender || undefined,
      }),
    });
    if (data?.token) setToken(data.token);
    return data;
  },

  /** Refresh current user info by stored token. */
  async me(): Promise<SocialUser> {
    const data = await request<{ user: SocialUser }>("/api/social");
    return data.user;
  },

  async search(q: string): Promise<SearchResult[]> {
    const data = await request<{ results: SearchResult[] }>(`/api/search?q=${encodeURIComponent(q)}`);
    return data.results ?? [];
  },

  async getFriends(): Promise<FriendsResponse> {
    return request<FriendsResponse>("/api/friends");
  },

  async sendFriendRequest(userId: number): Promise<void> {
    await request("/api/friends", {
      method: "POST",
      body: JSON.stringify({ userId }),
    });
  },

  async friendAction(
    action: "accept" | "decline" | "cancel" | "remove",
    opts: { requestId?: number; userId?: number } = {}
  ): Promise<void> {
    await request("/api/friends/action", {
      method: "POST",
      body: JSON.stringify({ action, requestId: opts.requestId, userId: opts.userId }),
    });
  },

  async createSession(placeId: string, placeTitle: string, placeRevision?: string): Promise<SessionInfo> {
    const data = await request<{ session: SessionInfo }>("/api/sessions", {
      method: "POST",
      body: JSON.stringify({ placeId, placeTitle, placeRevision }),
    });
    return data.session;
  },

  async joinSession(code: string): Promise<SessionInfo | null> {
    try {
      const data = await request<{ session: SessionInfo }>("/api/sessions", {
        method: "POST",
        body: JSON.stringify({ code }),
      });
      return data.session ?? null;
    } catch (err) {
      if (err instanceof ApiError && err.status === 404) return null;
      throw err;
    }
  },

  async getSessionInfo(code: string): Promise<SessionInfo | null> {
    try {
      const data = await request<{ session: SessionInfo }>(`/api/sessions?code=${encodeURIComponent(code)}`);
      return data.session ?? null;
    } catch (err) {
      if (err instanceof ApiError && err.status === 404) return null;
      throw err;
    }
  },

  async leaveSession(sessionId: string): Promise<void> {
    await request(`/api/sessions?id=${encodeURIComponent(sessionId)}`, { method: "DELETE" });
  },

  async syncSession(
    sessionId: string,
    pos: { x: number; y: number; z: number },
    state: Partial<Pick<RemotePlayer, "face" | "grounded" | "coins" | "deaths" | "stage" | "won" | "avatarColors" | "equippedItems" | "equippedKey">> = {}
  ): Promise<RemotePlayer[]> {
    const data = await request<{ players: RemotePlayer[] }>("/api/sessions/sync", {
      method: "POST",
      body: JSON.stringify({ sessionId, x: pos.x, y: pos.y, z: pos.z, ...state }),
    });
    return data.players ?? [];
  },

  async getSessionChat(sessionId: string): Promise<SessionChatMessage[]> {
    const data = await request<{ messages: SessionChatMessage[] }>(
      `/api/sessions/chat?sessionId=${encodeURIComponent(sessionId)}`
    );
    return data.messages ?? [];
  },

  async sendSessionChat(sessionId: string, text: string): Promise<SessionChatMessage> {
    const data = await request<{ message: SessionChatMessage }>("/api/sessions/chat", {
      method: "POST",
      body: JSON.stringify({ sessionId, text }),
    });
    return data.message;
  },

  async pingPresence(status: "online" | "in_game" | "in_studio"): Promise<void> {
    await request("/api/presence", {
      method: "POST",
      body: JSON.stringify({ status }),
    });
  },

  async getChatThreads(): Promise<ChatThread[]> {
    const data = await request<{ threads: ChatThread[] }>("/api/chat");
    return data.threads ?? [];
  },

  async getChatMessages(peerId: number): Promise<ChatMessage[]> {
    const data = await request<{ messages: ChatMessage[] }>(`/api/chat?peer=${peerId}`);
    return data.messages ?? [];
  },

  async sendChatMessage(peerId: number, text: string): Promise<ChatMessage> {
    const data = await request<{ message: ChatMessage }>("/api/chat", {
      method: "POST",
      body: JSON.stringify({ toId: peerId, text }),
    });
    return data.message;
  },

  async deleteChatThread(peerId: number): Promise<void> {
    await request(`/api/chat?peer=${peerId}`, { method: "DELETE" });
  },

  /** Публичный профиль пользователя (для страницы профиля друга). */
  async getPublicProfile(userId: number): Promise<PublicProfile> {
    const data = await request<{ profile: PublicProfile }>(`/api/profile/${userId}`);
    return data.profile;
  },

  /** Обновление своего публичного профиля (bio, handle, статус-квота, цвета). */
  async updatePublicProfile(
    fields: Partial<Pick<PublicProfile, "bio" | "handle" | "coverStyle" | "statusQuote" | "avatarColor">>
  ): Promise<PublicProfile> {
    const data = await request<{ profile: PublicProfile }>("/api/profile", {
      method: "PUT",
      body: JSON.stringify(fields),
    });
    return data.profile;
  },

  /** Синхронизация итогов игровых сессий на сервер (видно друзьям). */
  async syncGameStats(stats: GameStatSync[]): Promise<void> {
    await request("/api/profile/stats", {
      method: "POST",
      body: JSON.stringify({ stats }),
    });
  },

  /** Поставить/снять лайк на студийном проекте (toggle).
   *  Требует входа: лайк привязывается к аккаунту (project_likes),
   *  повторными кликами накрутить невозможно. */
  async toggleProjectLike(projectId: number): Promise<{ liked: boolean; likesCount: number }> {
    return request<{ liked: boolean; likesCount: number }>(`/api/projects/${projectId}/like`, {
      method: "POST",
    });
  },

  /** Инкремент счётчика просмотров студийной карты (при запуске из профиля
   *  создателя или из лаунчера). Счётчик «N просмотров» в карточке
   *  CreatorProjectCard живёт за счёт этого вызова. */
  async incrementProjectViews(projectId: number): Promise<void> {
    await request(`/api/projects/${projectId}`, {
      method: "PUT",
      body: JSON.stringify({ action: "increment_views" }),
    });
  },

  async getProjectReviews(projectId: number): Promise<{
    average: number;
    count: number;
    reviews: Array<{ id: number; rating: number; comment: string; user: { name: string } | null }>;
  }> {
    return request(`/api/projects/${projectId}/reviews`);
  },

  async submitProjectReview(projectId: number, rating: number, comment: string): Promise<{ average: number; count: number }> {
    return request(`/api/projects/${projectId}/reviews`, {
      method: "POST",
      body: JSON.stringify({ rating, comment }),
    });
  },

  /** Получить реальное количество активных игроков по placeId.
   *  Не требует авторизации. */
  async getActivePlayers(): Promise<{ counts: Record<string, number>; totalOnline: number }> {
    const res = await fetch(`${getApiBase()}/api/sessions/active`);
    if (!res.ok) return { counts: {}, totalOnline: 0 };
    return res.json();
  },

  // ==========================================================================
  // AVATAR SHOP / CATALOG
  // ==========================================================================

  /** Список предметов каталога.
   *  opts.scope: shop (все одобренные), mine (созданные мной), inventory (мои).
   *  opts.me=true — сервер добавит owned/equipped для текущего пользователя. */
  async getCatalog(
    opts: { scope?: "shop" | "mine" | "inventory"; type?: CatalogItemType; me?: boolean } = {}
  ): Promise<CatalogItem[]> {
    const params = new URLSearchParams();
    params.set("scope", opts.scope ?? "shop");
    if (opts.type) params.set("type", opts.type);
    if (opts.me) params.set("me", "1");
    const data = await request<CatalogListResponse>(`/api/catalog?${params.toString()}`);
    return data.items ?? [];
  },

  /** Получить ОДИН предмет каталога ПОЛНОСТЬЮ (включая импортированную модель
   *  modelData/modelFormat/modelName). Нужно для мультиплеера: удалённый игрок
   *  получает в sync только itemId + облегчённые данные, а по этому методу
   *  догружает модель, чтобы показать реальный FBX/GLB на чужом аватаре. */
  async getCatalogItem(itemId: number): Promise<CatalogItem | null> {
    const data = await request<CatalogListResponse>(`/api/catalog?id=${itemId}`);
    return data.items?.[0] ?? null;
  },

  /** Создать предмет (уходит на модерацию админу, статус pending).
   *  `price` — цена в GBX, которую задаёт создатель; админ может отредактировать её. */
  async createCatalogItem(payload: {
    name: string;
    description: string;
    type: CatalogItemType;
    data: Record<string, unknown>;
    thumbnail?: string;
    price?: number;
  }): Promise<CatalogItem> {
    const data = await request<{ item: CatalogItem }>("/api/catalog", {
      method: "POST",
      body: JSON.stringify({ action: "create", ...payload }),
    });
    return data.item;
  },

  /** Купить предмет за GBX — списывает баланс и добавляет в инвентарь. */
  async buyCatalogItem(itemId: number): Promise<CatalogBuyResponse> {
    return request<CatalogBuyResponse>("/api/catalog", {
      method: "POST",
      body: JSON.stringify({ action: "buy", itemId }),
    });
  },

  /** Надеть предмет (проверка владения на сервере). */
  async equipCatalogItem(itemId: number): Promise<{ ok: boolean; message: string }> {
    return request<{ ok: boolean; message: string }>("/api/catalog", {
      method: "POST",
      body: JSON.stringify({ action: "equip", itemId }),
    });
  },

  /** Снять предмет с экипировки по типу. */
  async unequipCatalogItem(type: CatalogItemType): Promise<{ ok: boolean; message: string }> {
    return request<{ ok: boolean; message: string }>("/api/catalog", {
      method: "POST",
      body: JSON.stringify({ action: "unequip", type }),
    });
  },

  /** Сохранить положение надетого подвижного предмета (хат/аксессуар/гаджет) —
   *  per-wearer transform, который рендерится на аватаре в редакторе и в игре. */
  async saveItemTransform(
    type: CatalogItemType,
    transform: ItemTransform
  ): Promise<{ ok: boolean; message: string }> {
    return request<{ ok: boolean; message: string }>("/api/catalog", {
      method: "POST",
      body: JSON.stringify({ action: "set_transform", type, ...transform }),
    });
  },

  /** Подарить GBX другому игроку. Списывает с баланса отправителя. */
  async gift(toUserId: number, amount: number): Promise<{ ok: boolean; message: string; balance: number }> {
    return request<{ ok: boolean; message: string; balance: number }>("/api/gift", {
      method: "POST",
      body: JSON.stringify({ toUserId, amount }),
    });
  },

  /** Пожаловаться на игрока (жалоба уходит модераторам). */
  async report(
    playerId: number,
    payload: { reason: string; details?: string; severity?: "low" | "medium" | "high" }
  ): Promise<{ ok: boolean; message?: string; report?: unknown }> {
    return request<{ ok: boolean; message?: string; report?: unknown }>("/api/reports", {
      method: "POST",
      body: JSON.stringify({ playerId, ...payload }),
    });
  },

  /** Discover ranked experiences. */
  async getDiscover(): Promise<{ trending: unknown[]; recommended: unknown[]; updatedAt: string }> {
    return request<{ trending: unknown[]; recommended: unknown[]; updatedAt: string }>("/api/discover");
  },

  /** Creator dashboard data for the signed-in account. */
  async getCreatorAnalytics(): Promise<Record<string, unknown>> {
    return request<Record<string, unknown>>("/api/creator/analytics");
  },

  /** User safety: block or mute another account. */
  async setSafetyUser(userId: number, mode: "block" | "mute"): Promise<{ ok: boolean; mode: string }> {
    return request<{ ok: boolean; mode: string }>("/api/safety", {
      method: "POST",
      body: JSON.stringify({ userId, mode }),
    });
  },

  async unblockUser(userId: number, mode?: "block" | "mute"): Promise<{ ok: boolean }> {
    return request<{ ok: boolean }>("/api/safety", {
      method: "POST",
      body: JSON.stringify({ action: "remove", userId, mode }),
    });
  },

  async getSafetyBlocks(): Promise<{ blocks: Array<{ id: number; userId: number; mode: string }> }> {
    return request<{ blocks: Array<{ id: number; userId: number; mode: string }> }>("/api/safety");
  },

  async sendVoiceSignal(
    sessionId: string,
    toUserId: number,
    type: "offer" | "answer" | "ice",
    payload: Record<string, unknown>
  ): Promise<void> {
    await request("/api/voice", {
      method: "POST",
      body: JSON.stringify({ sessionId, toUserId, type, payload }),
    });
  },

  async getVoiceSignals(sessionId: string): Promise<Array<{
    id: string;
    fromUserId: number;
    type: "offer" | "answer" | "ice";
    payload: Record<string, unknown>;
  }>> {
    const data = await request<{ signals: Array<{
      id: string;
      fromUserId: number;
      type: "offer" | "answer" | "ice";
      payload: Record<string, unknown>;
    }> }>(`/api/voice?sessionId=${encodeURIComponent(sessionId)}`);
    return data.signals ?? [];
  },

  // ==========================================================================
  // NOTIFICATIONS + EVENTS (launcher bell / home-page event cards)
  // ==========================================================================

  /** Уведомления текущего игрока: подарки GBX, выданные роли, начисления. */
  async getNotifications(): Promise<UserNotification[]> {
    const data = await request<{ notifications: UserNotification[] }>("/api/notifications");
    return data.notifications ?? [];
  },

  /** Отметить уведомления прочитанными. Без id — все сразу. */
  async markNotificationsRead(id?: string): Promise<void> {
    await request("/api/notifications", {
      method: "POST",
      body: JSON.stringify({ id: id ?? null }),
    });
  },

  /** Активные и запланированные события (админ-панель → карточки на главной). */
  async getActiveEvents(): Promise<GreenbloxEvent[]> {
    const data = await request<{ events: GreenbloxEvent[] }>("/api/events");
    return data.events ?? [];
  },

  // ==========================================================================
  // WALLET / GB STORE (marketplace "Buy GB" page)
  // ==========================================================================

  /** Витрина GB: бонусные наборы, обычные пакеты и подписки Premium.
   *  Цены приходят с сервера — клиент их не хардкодит и не может подделать. */
  async getWalletCatalog(): Promise<WalletCatalog> {
    const data = await request<{ packages: WalletCatalog }>("/api/wallet");
    return data.packages ?? { bonus: [], packs: [], premium: [] };
  },

  /** Демо-покупка GB: зачисляет GB на баланс и пишет транзакцию.
   *  Реальный платёжный шлюз не подключён (см. /api/wallet). */
  async purchaseGb(packageId: string): Promise<WalletPurchaseResponse> {
    return request<WalletPurchaseResponse>("/api/wallet", {
      method: "POST",
      body: JSON.stringify({ action: "purchase_gb", packageId }),
    });
  },

  // ==========================================================================
  // PREMIUM SUBSCRIPTION (status / purchase / claim / auto-renew)
  // ==========================================================================

  /** Статус подписки + каталог ступеней. Без токена status = null. */
  async getPremium(): Promise<PremiumInfo> {
    return request<PremiumInfo>("/api/premium");
  },

  /** Оформить/продлить Premium (демо-оплата; id = premium450|1000|2200). */
  async purchasePremium(packageId: string): Promise<WalletPurchaseResponse> {
    return request<WalletPurchaseResponse>("/api/wallet", {
      method: "POST",
      body: JSON.stringify({ action: "purchase_premium", packageId }),
    });
  },

  /** Забрать ежемесячное начисление GB (если доступно). */
  async claimPremium(): Promise<PremiumActionResult> {
    return request<PremiumActionResult>("/api/premium", {
      method: "POST",
      body: JSON.stringify({ action: "claim" }),
    });
  },

  /** Включить/выключить автопродление подписки. */
  async setPremiumRenew(renew: boolean): Promise<PremiumActionResult> {
    return request<PremiumActionResult>("/api/premium", {
      method: "POST",
      body: JSON.stringify({ action: renew ? "resume" : "cancel" }),
    });
  },

  // ==========================================================================
  // TRADE (limited items, Premium only)
  // ==========================================================================

  /** Мои предложения обмена (входящие + исходящие). */
  async getTrades(): Promise<TradeListResponse> {
    return request<TradeListResponse>("/api/trade");
  },

  /** Мои предложения + Limited-предметы другого игрока (для формы обмена). */
  async getTradesWithPartner(userId: number): Promise<TradeListResponse> {
    return request<TradeListResponse>(`/api/trade?userId=${encodeURIComponent(userId)}`);
  },

  /** Предложить обмен: отдаю offerItemId, запрашиваю requestItemId (опц.). */
  async createTrade(input: {
    toId: number;
    offerItemId: number;
    requestItemId?: number | null;
  }): Promise<{ ok: boolean; offer: TradeOffer }> {
    return request<{ ok: boolean; offer: TradeOffer }>("/api/trade", {
      method: "POST",
      body: JSON.stringify({ action: "create", ...input }),
    });
  },

  /** Принять / отклонить / отменить предложение обмена. */
  async tradeAction(
    action: "accept" | "decline" | "cancel",
    offerId: number
  ): Promise<{ ok: boolean; message: string }> {
    return request<{ ok: boolean; message: string }>("/api/trade", {
      method: "POST",
      body: JSON.stringify({ action, offerId }),
    });
  },
};
