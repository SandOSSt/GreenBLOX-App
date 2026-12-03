/** Карточка друга на главной: живой соцграф (статус, сессия) или локальный список. */
export type HomeFriendCard = {
  id: string;
  name: string;
  color: string;
  activity?: string;
  status?: string;
  session?: { code: string; placeTitle?: string };
};
