import { useCallback, useEffect, useState } from "react";
import { socialApi, type GreenbloxEvent, type UserNotification } from "./api";

export interface NotificationsState {
  notifications: UserNotification[];
  events: GreenbloxEvent[];
  unread: number;
  loading: boolean;
  error: string | null;
  refresh: () => Promise<void>;
  markRead: (id: string) => Promise<void>;
  markAllRead: () => Promise<void>;
}

const NOTIFICATIONS_POLL_MS = 8000;
const EVENTS_POLL_MS = 30000;

/** Уведомления (подарки GBX, роли) и события админ-панели для лаунчера.
 *  Работает только при входе (enabled) — опрашивает studio /api/notifications
 *  и /api/events, показывая их в колокольчике и карточками на главной. */
export function useNotifications(enabled: boolean): NotificationsState {
  const [notifications, setNotifications] = useState<UserNotification[]>([]);
  const [events, setEvents] = useState<GreenbloxEvent[]>([]);
  const [loading, setLoading] = useState(true);
  const [error, setError] = useState<string | null>(null);

  const refresh = useCallback(async () => {
    if (!enabled) return;
    try {
      const [notes, evts] = await Promise.all([
        socialApi.getNotifications(),
        socialApi.getActiveEvents(),
      ]);
      setNotifications(notes);
      setEvents(evts);
      setError(null);
    } catch (err: any) {
      setError(err?.message ?? "Не удалось загрузить уведомления");
    } finally {
      setLoading(false);
    }
  }, [enabled]);

  useEffect(() => {
    if (!enabled) return;
    refresh();
    const notificationsTimer = window.setInterval(refresh, NOTIFICATIONS_POLL_MS);
    return () => window.clearInterval(notificationsTimer);
  }, [enabled, refresh]);

  // События обновляем чуть реже — они меняются только при действии админа.
  useEffect(() => {
    if (!enabled) return;
    const eventsTimer = window.setInterval(() => {
      socialApi.getActiveEvents().then(setEvents).catch(() => {});
    }, EVENTS_POLL_MS);
    return () => window.clearInterval(eventsTimer);
  }, [enabled]);

  const markRead = useCallback(async (id: string) => {
    setNotifications((prev) => prev.map((n) => (n.id === id ? { ...n, read: true } : n)));
    await socialApi.markNotificationsRead(id).catch(() => {});
  }, []);

  const markAllRead = useCallback(async () => {
    setNotifications((prev) => prev.map((n) => ({ ...n, read: true })));
    await socialApi.markNotificationsRead().catch(() => {});
  }, []);

  const unread = notifications.filter((n) => !n.read).length;

  return { notifications, events, unread, loading, error, refresh, markRead, markAllRead };
}
