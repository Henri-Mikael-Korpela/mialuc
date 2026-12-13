// The number of wrong results is 0, also for text that JavaScript passes.
console.log("Wrong results:", Number(wrong_results()));
console.log("From JavaScript, 1 and 0:", Number(from_outside("same", "same")),
    Number(from_outside("same", "not")));
