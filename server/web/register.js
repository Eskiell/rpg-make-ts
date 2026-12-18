"use strict";

const form = document.querySelector("form");
const submit = form.querySelector("button");
const issue = document.querySelector("[role=alert]");
const nameField = document.querySelector("#user");
const password = document.querySelector("#password");
const confirmation = document.querySelector("#confirm");
form.addEventListener("submit", async event => {
    event.preventDefault();
    if (submit.disabled) return;
    issue.textContent = "";
    if (password.value !== confirmation.value) {
        issue.textContent = "The passwords do not match.";
        confirmation.focus();
        return;
    }
    submit.disabled = true;
    submit.textContent = "Creating account…";
    try {
        const response = await fetch("/api/register", {
            method: "POST", credentials: "omit", redirect: "error", cache: "no-store",
            headers: { "Content-Type": "application/json" },
            body: JSON.stringify({ name: nameField.value.trim(), password: password.value }),
        });
        const result = await response.json();
        if (!response.ok || !result.ok) {
            issue.textContent = result.error || "Could not create the account.";
            return;
        }
        form.reset();
        form.hidden = true;
        document.querySelector("h1").textContent = "Account created";
        document.querySelector("#intro").hidden = true;
        document.querySelector("#welcome").hidden = false;
        document.querySelector("#welcome").focus();
    } catch {
        issue.textContent = "Cannot reach the world. Please try again.";
    } finally {
        submit.disabled = false;
        submit.textContent = "Create account";
    }
});
