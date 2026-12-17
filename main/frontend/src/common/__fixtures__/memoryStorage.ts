// A localStorage for the tests: the unit tests run in node, which has none, and the integration
// tests need one that starts empty for every test.
export const makeMemoryStorage = () => {
  const items = new Map<string, string>();
  return {
    getItem: (key: string) => items.get(key) ?? null,
    setItem: (key: string, value: string) => {
      items.set(key, value);
    },
    removeItem: (key: string) => {
      items.delete(key);
    },
  };
};

export type MemoryStorage = ReturnType<typeof makeMemoryStorage>;
