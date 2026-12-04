# Your voice assistant

It listens for its wake word, **"Okay Nabu"** unless you pick another, answers out loud, and talks to the AI service
you choose. You set it up once from a phone.

## What you need

- A 2.4 GHz Wi-Fi network and its password.
- An [OpenAI API key](https://platform.openai.com/api-keys), or a server of your own that speaks OpenAI's Realtime
  API. OpenAI bills your account for what you use.

## Set it up

1. Plug it in. The ring pulses orange.
2. On your phone, join the Wi-Fi network called **voice-pe-** followed by six characters. Write that name down. Your
   phone may say the network has no internet: stay on it.
3. Open **http://192.168.7.1** (many phones offer this themselves). Pick your Wi-Fi, enter its password and save.
4. Within 60 seconds, **press the centre button** while the ring pulses white. The device restarts and joins your
   Wi-Fi.
5. Put your phone back on your own Wi-Fi and open **https://voice-pe-xxxxxx.local**, with your device's name. If that
   address doesn't open, use the device's IP address from your router's list.
6. Your browser warns about the certificate, because the device made its own. Choose to continue.
7. Choose a password of at least 8 characters.
8. On **Settings**, paste your API key and save.

Now say **"Okay Nabu"**, wait for the blue ring, and ask. You can also just press the centre button.

## If it talks over you, or is slow to answer

Under **Taking turns** on **Settings**, it judges whether you have finished. Set eagerness to **low** if it cuts in
while you think, or **high** if you wait too long. If it still cuts in between sentences, choose **you pause for a
set time** and give a pause such as 1200 ms.

## Wake word

On **Settings** you can pick **Okay Nabu**, **Hey Jarvis**, **Hey Mycroft** or **Alexa**; one works at a time. If it
often misses you, choose a higher sensitivity; if it wakes by mistake, a lower one. Save, and it applies at once.

## Every day

| Ring | Meaning |
|---|---|
| Blue | Listening |
| Dim blue | Listening for your reply: just talk |
| Yellow | Thinking |
| Green | Speaking |
| Red, briefly | Something failed. **Settings** says what |

- **Centre button:** starts a question, or stops one.
- **Wake word while it speaks:** it stops and listens.
- **Dial:** volume.
- **Side switch:** mutes the microphone.
- It does not listen to what you say while it speaks; only the wake word or the button stops it.

## Conversations

After a reply the ring turns dim blue for a few seconds: answer without the wake word. Say nothing and it stops
listening.

It remembers the conversation for 5 minutes after the last reply, so "tell me more" still works. To make it forget at
once, press the button while the ring is dim blue. Anyone who wakes it within that time joins the same conversation.
**Settings** changes how long it remembers, or turns off listening again. Saving settings also starts afresh.

## The settings page

- **Settings:** server, model, API key, how the assistant should behave, its voice, when your turn ends, the conversation, the wake word.
- **Wi-Fi:** move it to another network.
- **Logs:** what it heard and answered, and any errors. Cleared when it restarts.
- **Device:** change your password; firmware version.

## If something is wrong

- **It lost your Wi-Fi:** after about a minute it opens its own network again. Repeat steps 2 to 4.
- **Forgot your password, or giving it away:** hold the centre button for 10 seconds until the ring has filled red.
  This erases your Wi-Fi, settings, API key and password.

## Privacy

The wake word is recognised on the device. After it, or a button press, what you say is sent to the server in
**Settings** (OpenAI unless you change it) until you stop speaking. That includes what you say while the ring is dim
blue. Your API key stays on the device and is never
shown again.
